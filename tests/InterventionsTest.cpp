// Testes dos bastidores (ações pagas antes da aposta).
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "Interventions.h"
#include "TestCheck.h"

namespace {

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

std::vector<bool> Guards(int n, std::initializer_list<int> guarded)
{
    std::vector<bool> g(static_cast<std::size_t>(n), false);
    for (int i : guarded) g[static_cast<std::size_t>(i)] = true;
    return g;
}

void TestCatalog()
{
    std::set<std::string> names;
    for (int i = 0; i < ACTION_COUNT; ++i) {
        const ActionInfo& info = GetActionInfo(static_cast<Action>(i));
        CHECK(static_cast<int>(info.action) == i);
        CHECK(info.cost > 0);
        names.insert(info.name);
    }
    CHECK(names.size() == static_cast<std::size_t>(ACTION_COUNT));
    CHECK(!GetActionInfo(Action::Dossier).countsAsAction && !GetActionInfo(Action::Dossier).guardable);
    CHECK(!GetActionInfo(Action::Trap).guardable && !GetActionInfo(Action::Trap).reported);
    CHECK(GetActionInfo(Action::Sleeper).fineMultiplier == 2 && GetActionInfo(Action::Sleeper).forbiddenLastRace);
    CHECK(!GetActionInfo(Action::Sleeper).reported);
}

void TestBuyAndEffects()
{
    auto roster = GenerateRoster(6, 1u);
    Backstage b(Guards(6, {}), 5u, false, 2);
    CHECK(b.ActionsUsed() == 0 && b.MaxActions() == 2 && !b.AnyEffect());

    // Dossiê não gasta ação e revela
    PurchaseResult r = b.Buy(Action::Dossier, 3, 100, roster);
    CHECK(r.accepted && !r.blocked && r.cost == 10 && r.fine == 0);
    CHECK(b.Revealed(3) && !b.Revealed(2) && b.ActionsUsed() == 0 && !b.AnyEffect());
    CHECK(!b.KnownGuarded(3));
    CHECK(b.CanBuy(Action::Dossier, 3, 100) == "JA FEITO NESTE RATO");

    r = b.Buy(Action::Steroids, 1, 90, roster);
    CHECK(r.accepted && r.cost == 40 && b.ActionsUsed() == 1 && b.AnyEffect());
    CHECK(Near(b.Effects().speedMul[1], STEROIDS_SPEED));
    CHECK(b.News().size() == 1 && b.News()[0] == "ANABOLIZANTE EM AZUL");

    // Rasteira mexe no elenco na hora
    const float before = roster[2].speedMod;
    CHECK(b.CanBuy(Action::Trip, 2, GetActionInfo(Action::Trip).cost - 1) == "SALDO INSUFICIENTE");
    r = b.Buy(Action::Trip, 2, 90, roster);
    CHECK(r.accepted && Near(roster[2].speedMod, before * TRIP_SPEED));
    CHECK(b.ActionsUsed() == 2);

    // Limite de ações; dossiê ainda permitido
    CHECK(b.CanBuy(Action::Shrink, 0, 1000) == "SEM ACOES NESTA CORRIDA");
    r = b.Buy(Action::Shrink, 0, 1000, roster);
    CHECK(!r.accepted && r.cost == 0 && r.message == "SEM ACOES NESTA CORRIDA");
    CHECK(b.CanBuy(Action::Dossier, 0, 1000).empty());
    CHECK(b.Spent() == 10 + 40 + GetActionInfo(Action::Trip).cost && b.Fines() == 0);

    // Saldo e alvo inválidos
    Backstage c(Guards(6, {}), 5u, false, 3);
    CHECK(c.CanBuy(Action::Sleeper, 0, GetActionInfo(Action::Sleeper).cost - 1) == "SALDO INSUFICIENTE");
    CHECK(c.CanBuy(Action::Sleeper, 6, 999) == "RATO INVALIDO");
    CHECK(c.CanBuy(Action::Sleeper, -1, 999) == "RATO INVALIDO");

    // Engordar + encolher se compensam; queijo e ratoeira
    c.Buy(Action::Fatten, 4, 999, roster);
    c.Buy(Action::Shrink, 4, 999, roster);
    CHECK(Near(c.Effects().sizeMul[4], FATTEN_SIZE * SHRINK_SIZE));
    c.Buy(Action::Trap, 5, 999, roster);
    CHECK(c.Effects().traps[5] == TRAPS_PER_PURCHASE);
    CHECK(c.News().size() == 2); // ratoeira não sai no jornal
}

void TestGuardsAndFines()
{
    auto roster = GenerateRoster(6, 2u);
    Backstage b(Guards(6, {0, 3}), 9u, false, 3);
    CHECK(b.IsHouseGuarded(0) && b.IsHouseGuarded(3) && !b.IsHouseGuarded(1));
    CHECK(!b.KnownGuarded(0));

    // Dossiê revela a guarda
    b.Buy(Action::Dossier, 0, 500, roster);
    CHECK(b.KnownGuarded(0));

    // Ação bloqueada: paga custo + multa, gasta a ação, nada acontece
    const float speedBefore = roster[3].speedMod;
    PurchaseResult r = b.Buy(Action::Trip, 3, 500, roster);
    const int trip = GetActionInfo(Action::Trip).cost;
    CHECK(r.accepted && r.blocked && r.cost == trip && r.fine == trip);
    CHECK(Near(roster[3].speedMod, speedBefore));
    CHECK(b.KnownGuarded(3) && b.ActionsUsed() == 1 && !b.AnyEffect());
    CHECK(r.message == "FLAGRADO: ROSA TEM GUARDA. MULTA " + std::to_string(trip));
    CHECK(b.News().empty());

    // Sonífero bloqueado: multa dobrada, limitada ao que sobra no saldo
    r = b.Buy(Action::Sleeper, 0, 500, roster);
    const int sleeper = GetActionInfo(Action::Sleeper).cost;
    CHECK(r.blocked && r.cost == sleeper && r.fine == 2 * sleeper);
    CHECK(!b.Effects().sleeper[0]);
    Backstage poor(Guards(6, {0}), 9u, false, 3);
    r = poor.Buy(Action::Sleeper, 0, sleeper + 50, roster);
    CHECK(r.blocked && r.fine == 50);
    CHECK(poor.Fines() == 50 && poor.Spent() == sleeper);

    // Ratoeira ignora a guarda
    r = b.Buy(Action::Trap, 3, 500, roster);
    CHECK(r.accepted && !r.blocked && b.Effects().traps[3] == TRAPS_PER_PURCHASE && b.AnyEffect());
}

void TestSleeperRules()
{
    auto roster = GenerateRoster(6, 3u);
    Backstage last(Guards(6, {}), 1u, true, 2);
    CHECK(last.CanBuy(Action::Sleeper, 1, 999) == "PROIBIDO NA ULTIMA CORRIDA");
    CHECK(last.CanBuy(Action::Steroids, 1, 999).empty());

    // A chance do sonífero fica perto de 50% e o instante dentro da faixa
    int works = 0;
    const int trials = 2000;
    for (int s = 0; s < trials; ++s) {
        Backstage b(Guards(6, {}), static_cast<std::uint32_t>(s), false, 2);
        b.Buy(Action::Sleeper, 2, 999, roster);
        works += b.Effects().sleeper[2] ? 1 : 0;
        CHECK(b.Effects().sleeperAt[2] >= 0.15f && b.Effects().sleeperAt[2] <= 0.60f);
        CHECK(b.AnyEffect()); // mesmo falhando, a busca de corrida acontece (não vaza o resultado)
    }
    std::printf("  sonifero: %d de %d fizeram efeito\n", works, trials);
    CHECK(works > trials * 0.45 && works < trials * 0.55);
}

void TestHouseGuards()
{
    std::mt19937 rng(4u);
    const std::vector<float> p = {0.5f, 0.2f, 0.1f, 0.1f, 0.05f, 0.05f};
    int favorite = 0, ones = 0, twos = 0;
    const int trials = 3000;
    for (int i = 0; i < trials; ++i) {
        auto g = PickHouseGuards(p, rng);
        int count = 0;
        for (bool x : g) count += x ? 1 : 0;
        CHECK(count == 1 || count == 2);
        (count == 1 ? ones : twos)++;
        favorite += g[0] ? 1 : 0;
    }
    std::printf("  guarda da casa: favorito guardado em %d de %d; 1 guarda %d, 2 guardas %d\n", favorite, trials, ones,
                twos);
    CHECK(favorite > trials / 2);
    CHECK(ones > trials / 3 && twos > trials / 3);
    CHECK(PickHouseGuards({}, rng).empty());
    auto single = PickHouseGuards({1.0f}, rng);
    CHECK(single.size() == 1 && single[0]);
    // Probabilidades inválidas não travam o sorteio
    auto weird = PickHouseGuards({0.0f, std::nanf(""), -1.0f}, rng);
    CHECK(weird.size() == 3);
}

void TestTrapPositions()
{
    TileMap map = MustLoad("maps/dvd.txt");
    std::mt19937 rng(1u);
    auto pos = PickTrapPositions(map, 4, rng);
    CHECK(pos.size() == 4);
    std::set<std::pair<int, int>> cells;
    for (const glm::vec2& p : pos) {
        glm::ivec2 c = map.CellAt(p);
        CHECK(map.At(c.x, c.y) == Tile::Floor);
        cells.insert({c.x, c.y});
    }
    CHECK(cells.size() == 4);
    CHECK(PickTrapPositions(map, 0, rng).empty());
    std::mt19937 a(9u), b(9u);
    auto pa = PickTrapPositions(map, 3, a), pb = PickTrapPositions(map, 3, b);
    CHECK(pa.size() == pb.size());
    for (std::size_t i = 0; i < pa.size() && i < pb.size(); ++i) CHECK(pa[i] == pb[i]);
}

void TestApplyEffects()
{
    TileMap map = MustLoad("maps/dvd.txt");
    auto roster = GenerateRoster(6, 11u);
    RaceConfig base;
    const RaceConfig rosterCfg = RosterConfig(base, roster, map);

    // Sem efeitos: igual ao elenco
    RaceConfig same = ApplyEffects(rosterCfg, RaceEffects(6), map, 1u, 10.0f);
    CHECK(same.Validate(map).empty());
    CHECK(same.speedFactors == rosterCfg.speedFactors && same.traps.empty());

    RaceEffects fx(6);
    fx.speedMul[0] = STEROIDS_SPEED;
    fx.sizeMul[1] = SHRINK_SIZE;
    fx.badCheese[2] = true;
    fx.sleeper[3] = true;
    fx.sleeperAt[3] = 0.5f;
    fx.traps[4] = 2;
    RaceConfig cfg = ApplyEffects(rosterCfg, fx, map, 7u, 20.0f);
    CHECK(cfg.Validate(map).empty());
    CHECK(Near(cfg.speedFactors[0], rosterCfg.speedFactors[0] * STEROIDS_SPEED));
    CHECK(Near(cfg.traits[1].sizeFactor, rosterCfg.traits[1].sizeFactor * SHRINK_SIZE));
    CHECK(Near(cfg.traits[2].noiseDeg, BAD_CHEESE_NOISE_DEG));
    CHECK(Near(cfg.traits[3].stunAt, 10.0f) && Near(cfg.traits[3].stunDuration, SLEEPER_DURATION));
    CHECK(cfg.traits[0].stunAt < 0.0f);
    CHECK(cfg.traps.size() == 2 && cfg.traps[0].rat == 4 && cfg.traps[1].rat == 4);
    CHECK(Near(cfg.trapSize, map.tileSize * TRAP_SIZE_TILES) && Near(cfg.trapStun, TRAP_STUN));

    // Determinístico pela seed
    RaceConfig again = ApplyEffects(rosterCfg, fx, map, 7u, 20.0f);
    CHECK(again.traps.size() == cfg.traps.size() && again.traps[0].position == cfg.traps[0].position);

    // Configuração do elenco incompleta é completada
    RaceConfig bare = base;
    RaceConfig fixed = ApplyEffects(bare, RaceEffects(6), map, 1u, -1.0f);
    CHECK(fixed.speedFactors.size() == 6 && fixed.traits.size() == 6 && fixed.Validate(map).empty());
}

// Efeitos de vários jogadores na mesma corrida
void TestCombineEffects()
{
    RaceEffects a(3), b(3), c(2); // c menor: ratos faltantes contam como neutros
    a.speedMul[0] = 1.18f;
    b.speedMul[0] = 1.18f;
    a.sizeMul[1] = 1.4f;
    b.sizeMul[1] = 0.7f;
    b.badCheese[2] = true;
    a.traps[2] = 2;
    b.traps[2] = 2;
    c.traps[0] = 2;
    a.sleeper[1] = false;
    a.sleeperAt[1] = 0.9f; // sonífero que falhou não define o momento
    b.sleeper[1] = true;
    b.sleeperAt[1] = 0.3f;
    c.sleeper[1] = true;
    c.sleeperAt[1] = 0.5f;

    const RaceEffects fx = CombineEffects({a, b, c}, 3);
    CHECK(fx.speedMul.size() == 3);
    CHECK(Near(fx.speedMul[0], 1.18f * 1.18f) && Near(fx.speedMul[1], 1.0f));
    CHECK(Near(fx.sizeMul[1], 1.4f * 0.7f) && Near(fx.sizeMul[0], 1.0f));
    CHECK(fx.badCheese[2] && !fx.badCheese[0]);
    CHECK(fx.traps[2] == 4 && fx.traps[0] == 2 && fx.traps[1] == 0);
    CHECK(fx.sleeper[1] && Near(fx.sleeperAt[1], 0.3f) && !fx.sleeper[0]);

    // Nenhum jogador: efeitos neutros
    const RaceEffects none = CombineEffects({}, 2);
    CHECK(none.speedMul.size() == 2 && Near(none.speedMul[1], 1.0f) && none.traps[0] == 0 && !none.sleeper[0]);
}

} // namespace

int main()
{
    TestCatalog();
    TestBuyAndEffects();
    TestGuardsAndFines();
    TestSleeperRules();
    TestHouseGuards();
    TestTrapPositions();
    TestApplyEffects();
    TestCombineEffects();
    return TestSummary("InterventionsTest");
}
