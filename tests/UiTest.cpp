// Testes do layout da interface (pixels de tela, sem OpenGL). Usa as fontes
// reais de assets/fonts/ para medir o texto.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "CameraRig.h"
#include "Font.h"
#include "Game.h"
#include "Jackpot.h"
#include "SeedFinder.h"
#include "TestCheck.h"
#include "Ui.h"

namespace {

FontSet g_fonts;

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

// Plano para o elenco atual; um rato quase sem chance gera uma odd longa (texto mais largo).
RacePlan MakePlan(const Game& game, std::uint32_t seed)
{
    const RaceConfig cfg = game.GetPlanConfig();
    RacePlan plan;
    plan.speedFactors = cfg.speedFactors;
    std::vector<int> wins(static_cast<std::size_t>(cfg.ratCount), 3);
    plan.odds = ComputeOdds(wins, 0.05f);
    plan.odds.probability[0] = 0.0001f;
    plan.raceSeed = seed;
    SimulationResult sim = SimulateRace(plan.MakeRaceConfig(cfg), game.GetMap(), seed, 3600.0f);
    plan.predictionValid = sim.finished;
    plan.predictedDuration = sim.duration;
    plan.predictedWinner = sim.winner;
    return plan;
}

UiFrame Build(const Game& game, const glm::vec2& screen, float progress = 0.0f, const JackpotReels* reels = nullptr,
              float time = 1.25f)
{
    UiContext ctx;
    ctx.screen = screen;
    ctx.fonts = &g_fonts;
    ctx.phase = game.GetPhase();
    ctx.progress = progress;
    ctx.reels = reels;
    ctx.time = time;
    return BuildScreenUi(game, ctx);
}

UiFrame BuildAs(const Game& game, GamePhase phase, const glm::vec2& screen)
{
    UiContext ctx;
    ctx.screen = screen;
    ctx.fonts = &g_fonts;
    ctx.phase = phase;
    return BuildScreenUi(game, ctx);
}

int Count(const UiFrame& ui, UiTag tag)
{
    int n = 0;
    for (const UiItem& r : ui.items) n += r.kind != UiKind::ClipBegin && r.kind != UiKind::ClipEnd && r.tag == tag;
    return n;
}

int CountKind(const UiFrame& ui, UiKind kind)
{
    int n = 0;
    for (const UiItem& r : ui.items) n += r.kind == kind;
    return n;
}

bool HasText(const UiFrame& ui, const std::string& text)
{
    for (const UiItem& r : ui.items)
        if (r.kind == UiKind::Text && r.text == text) return true;
    return false;
}

// Todo texto que o jogo mostra precisa ter glifo nas fontes
bool AllGlyphs(const std::string& text)
{
    return g_fonts.CanRender(text, theme::FontRole::Body);
}

bool Inside(const Rect& inner, const Rect& outer, float eps = 0.5f)
{
    return inner.Min().x >= outer.Min().x - eps && inner.Min().y >= outer.Min().y - eps &&
           inner.Max().x <= outer.Max().x + eps && inner.Max().y <= outer.Max().y + eps;
}

bool InsideScreen(const UiFrame& ui, const glm::vec2& screen)
{
    const Rect s{screen * 0.5f, screen * 0.5f};
    for (const UiItem& r : ui.items)
        if (!Inside(r.rect, s, 1e-3f)) return false;
    if (ui.mapSlot && !Inside(*ui.mapSlot, s, 1e-3f)) return false;
    return true;
}

// Bounding box de todos os itens com a tag
Rect Bounds(const UiFrame& ui, UiTag tag)
{
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const UiItem& r : ui.items) {
        if (r.tag != tag || r.kind == UiKind::ClipBegin || r.kind == UiKind::ClipEnd) continue;
        lo = glm::min(lo, r.rect.Min());
        hi = glm::max(hi, r.rect.Max());
    }
    return {(lo + hi) * 0.5f, (hi - lo) * 0.5f};
}

// Regras de legibilidade de todo quadro:
//  - todo texto tem glifo na fonte usada;
//  - textos de jogo (Text, Cursor, Timer) não se sobrepõem;
//  - cada um fica dentro de um painel, cronômetro ou moldura;
//  - os recortes (rolos) abrem e fecham aos pares.
void CheckText(const UiFrame& ui)
{
    std::vector<const UiItem*> texts;
    std::vector<const UiItem*> holders;
    int open = 0;
    bool balanced = true;
    for (const UiItem& r : ui.items) {
        if (r.kind == UiKind::ClipBegin) ++open;
        if (r.kind == UiKind::ClipEnd) balanced &= --open >= 0;
        if (r.kind == UiKind::Shape && (r.tag == UiTag::Panel || r.tag == UiTag::Timer || r.tag == UiTag::Frame))
            holders.push_back(&r);
        if (r.kind != UiKind::Text) continue;
        CHECK(g_fonts.CanRender(r.text, r.role));
        if (r.tag == UiTag::Text || r.tag == UiTag::Cursor || r.tag == UiTag::Timer) texts.push_back(&r);
    }
    CHECK(balanced && open == 0);
    bool apart = true, held = true;
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const Rect a = texts[i]->rect;
        for (std::size_t j = i + 1; j < texts.size(); ++j) {
            const Rect b = texts[j]->rect;
            // Meio pixel de tolerância: só sobreposição real conta
            if (Overlaps(Rect{a.center, a.halfSize - glm::vec2(0.5f)}, Rect{b.center, b.halfSize - glm::vec2(0.5f)})) {
                apart = false;
                std::fprintf(stderr, "  textos sobrepostos: '%s' x '%s'\n", texts[i]->text.c_str(),
                             texts[j]->text.c_str());
            }
        }
        bool inside = false;
        for (const UiItem* h : holders) inside |= Inside(a, h->rect);
        if (!inside) std::fprintf(stderr, "  texto fora do painel: '%s'\n", texts[i]->text.c_str());
        held &= inside;
    }
    CHECK(apart);
    CHECK(held);
}

// Mesa com mapa: a vaga do mapa existe, cabe na tela, respeita a proporção do
// mapa e não encosta no painel
void CheckMapSlot(const Game& game, const UiFrame& ui, const glm::vec2& screen)
{
    CHECK(ui.mapSlot.has_value());
    if (!ui.mapSlot) return;
    const Rect slot = *ui.mapSlot;
    CHECK(slot.halfSize.x > 10.0f && slot.halfSize.y > 10.0f);
    const glm::vec2 world = game.GetMap().WorldSize();
    CHECK(std::abs(slot.halfSize.x / slot.halfSize.y - world.x / world.y) < 0.03f * world.x / world.y);
    CHECK(!Overlaps(slot, Bounds(ui, UiTag::Panel)));
    CHECK(ui.mapLayer <= ui.items.size());
    // Mapa grande o bastante para planejar a aposta
    CHECK(slot.halfSize.x * slot.halfSize.y * 4.0f >= 0.08f * screen.x * screen.y);
}

const glm::vec2 SCREENS[] = {{1024, 768}, {1920, 1080}, {800, 600}, {640, 1000}, {3840, 2160}, {500, 400}};

// Área livre do vencedor: não encosta em nada da interface, cabe na tela e é grande
void CheckVictoryFocus(const Game& game, const glm::vec2& screen, const UiFrame& ui)
{
    const Rect focus = VictoryFocusRect(game, screen);
    CHECK(focus.halfSize.x > 0.0f && focus.halfSize.y > 0.0f);
    CHECK(focus.Min().x >= 0.0f && focus.Min().y >= 0.0f && focus.Max().x <= screen.x &&
          focus.Max().y <= screen.y);
    bool clear = true;
    for (const UiItem& r : ui.items) clear &= !Overlaps(r.rect, focus);
    CHECK(clear);
    const float area = focus.halfSize.x * focus.halfSize.y * 4.0f;
    CHECK(area >= 0.12f * screen.x * screen.y);
    CHECK(focus.halfSize.x * 2.0f >= 0.25f * screen.x && focus.halfSize.y * 2.0f >= 0.25f * screen.y);
}

void TestAllPhases()
{
    TileMap map = MustLoad("maps/dvd.txt");
    for (int rats : {1, 6, 8}) {
        RaceConfig base;
        base.ratCount = rats;
        base.countdown = 0.5f;
        Game game(base, map, 100);
        CHECK(game.StartSeason({"SOLO"}));

        for (const glm::vec2& screen : SCREENS) {
            // Preparing: jackpot com três rolos ao lado do mapa
            JackpotReels reels;
            for (int i = 0; i < 20; ++i) reels.Update(0.016f, 0.5f);
            auto prep = Build(game, screen, 0.5f, &reels);
            CHECK(InsideScreen(prep, screen));
            CHECK(Count(prep, UiTag::Reel) == 3);
            CHECK(CountKind(prep, UiKind::ClipBegin) == 3 && CountKind(prep, UiKind::ClipEnd) == 3);
            CHECK(Count(prep, UiTag::Bulb) > 8); // letreiro do gabinete e da moldura
            CHECK(Count(prep, UiTag::Panel) == 1);
            CHECK(!HasText(prep, "TUDO PRONTO!"));
            CheckText(prep);
            CheckMapSlot(game, prep, screen);
            CHECK(InsideScreen(Build(game, screen, 7.0f), screen)); // progresso fora da faixa
            // Rolos parados: pronto
            for (int i = 0; i < 400; ++i) reels.Update(0.016f, 1.0f);
            CHECK(HasText(Build(game, screen, 1.0f, &reels), "TUDO PRONTO!"));
        }

        CHECK(game.OnPlanReady(MakePlan(game, 5u), game.GetPlanGeneration()));
        CHECK(game.GetPhase() == GamePhase::Backstage);
        // A tela de odds pode continuar exibida enquanto os rolos param
        for (const glm::vec2& screen : SCREENS) {
            auto held = BuildAs(game, GamePhase::Preparing, screen);
            CHECK(InsideScreen(held, screen));
            CHECK(Count(held, UiTag::Reel) == 3);
        }
        // Bastidores: uma ficha por rato, duas linhas destacadas (rato e item)
        for (const glm::vec2& screen : SCREENS) {
            for (int row = 0; row < static_cast<int>(BackstageMenu().size()); ++row) {
                auto back = Build(game, screen);
                CHECK(InsideScreen(back, screen));
                CHECK(Count(back, UiTag::Swatch) == rats);
                CHECK(Count(back, UiTag::Highlight) == 2);
                CHECK(Count(back, UiTag::Cursor) > 0);
                CHECK(Count(back, UiTag::Panel) == 1);
                CHECK(AllGlyphs(game.MenuBlockReason(row)));
                CheckText(back);
                CheckMapSlot(game, back, screen);
                game.Handle(GameInput::SelectNext);
            }
        }
        // Dossiê e patrocínio aparecem como texto e marcador
        CHECK(game.GetMenuRow() == 0);
        CHECK(game.Handle(GameInput::Confirm)); // dossiê do rato 0
        CHECK(AllGlyphs(game.GetMessage()));
        for (int i = 0; i < static_cast<int>(BackstageMenu().size()); ++i) {
            if (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind == MenuKind::Sponsor) break;
            game.Handle(GameInput::SelectNext);
        }
        // Com 1 rato o patrocínio custa mais que o saldo: recusado, sem marcador
        const bool affordable = game.MenuBlockReason(game.GetMenuRow()).empty();
        CHECK(game.Handle(GameInput::Confirm) == affordable);
        CHECK(game.GetSeason().IsSponsoredBy(0, 0) == affordable);
        CHECK(affordable || rats == 1);
        for (const glm::vec2& screen : SCREENS) {
            auto back = Build(game, screen);
            CHECK(InsideScreen(back, screen));
            CheckText(back);
            if (affordable) CHECK(Count(back, UiTag::Marker) >= 1); // guarda conhecida também marca
        }
        while (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind != MenuKind::ToBetting)
            game.Handle(GameInput::SelectNext);
        CHECK(game.Handle(GameInput::Confirm));
        CHECK(game.GetPhase() == GamePhase::Betting);

        for (const glm::vec2& screen : SCREENS) {
            for (int sel = 0; sel < rats; ++sel) {
                auto bet = Build(game, screen);
                CHECK(InsideScreen(bet, screen));
                CHECK(Count(bet, UiTag::Swatch) == rats);       // uma ficha por rato
                CHECK(Count(bet, UiTag::BarBack) == rats);      // uma barra de velocidade por rato
                CHECK(Count(bet, UiTag::Highlight) == 1);       // uma linha destacada
                CHECK(Count(bet, UiTag::Cursor) > 0);           // cursor desenhado
                // Cursor dentro da linha destacada
                Rect hl = Bounds(bet, UiTag::Highlight), cur = Bounds(bet, UiTag::Cursor);
                CHECK(cur.Min().y >= hl.Min().y - 1e-3f && cur.Max().y <= hl.Max().y + 1e-3f);
                CheckText(bet);
                CheckMapSlot(game, bet, screen);
                game.Handle(GameInput::SelectNext);
            }
        }

        CHECK(game.Handle(GameInput::Confirm));
        game.Update(0.1f);
        for (const glm::vec2& screen : SCREENS) {
            auto racing = Build(game, screen);
            CHECK(InsideScreen(racing, screen));
            CHECK(!racing.mapSlot.has_value()); // arena: o mapa é a tela inteira
            CHECK(Count(racing, UiTag::Timer) > 0);
            CHECK(Count(racing, UiTag::Swatch) == 1); // cor apostada
            CheckText(racing);
            // Cronômetro no canto superior direito, selo da aposta no esquerdo, sem se tocar
            Rect timer = Bounds(racing, UiTag::Timer);
            CHECK(timer.center.x > screen.x * 0.5f && timer.center.y > screen.y * 0.5f);
            for (const UiItem& r : racing.items) {
                if (r.tag != UiTag::Timer) CHECK(!Overlaps(r.rect, timer));
            }
        }

        for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
        CHECK(game.GetPhase() == GamePhase::Result);
        for (const std::string& line : game.GetNews()) CHECK(AllGlyphs(line));
        for (const glm::vec2& screen : SCREENS) {
            auto result = Build(game, screen);
            CHECK(InsideScreen(result, screen));
            CHECK(Count(result, UiTag::Swatch) == 1); // só o vencedor no banner (sem selos de aposta)
            CheckVictoryFocus(game, screen, result);
            CheckText(result);
            Rect timer = Bounds(result, UiTag::Timer);
            bool clear = true;
            for (const UiItem& r : result.items) {
                if (r.tag != UiTag::Timer) clear &= !Overlaps(r.rect, timer);
            }
            // Em telas razoáveis o banner central não encosta no cronômetro
            if (screen.x >= 800.0f) CHECK(clear);
        }
    }

    // Janela minimizada ou sem fontes: nada
    TileMap map2 = MustLoad("maps/dvd.txt");
    Game game(RaceConfig{}, map2, 100);
    CHECK(Build(game, {0.0f, 0.0f}).items.empty());
    UiContext noFonts;
    noFonts.screen = {800.0f, 600.0f};
    CHECK(BuildScreenUi(game, noFonts).items.empty());
}

// Joga a temporada inteira passando por Resolving, Result com jornal e SeasonOver
void TestResolvingAndSeasonOver()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base;
    base.countdown = 0.0f;
    Game game(base, map, 200);
    CHECK(game.StartSeason({"SOLO"}));
    for (int race = 1; race <= 3; ++race) {
        CHECK(game.OnPlanReady(MakePlan(game, 80u + static_cast<std::uint32_t>(race)), game.GetPlanGeneration()));
        // Ratoeira no rato 0 (a guarda não bloqueia): força Resolving
        while (game.GetMenuRow() != static_cast<int>(Action::Trap)) game.Handle(GameInput::SelectNext);
        CHECK(game.Handle(GameInput::Confirm));
        while (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind != MenuKind::ToBetting)
            game.Handle(GameInput::SelectNext);
        CHECK(game.Handle(GameInput::Confirm));
        CHECK(game.Handle(GameInput::Confirm));
        CHECK(game.GetPhase() == GamePhase::Resolving);
        for (const glm::vec2& screen : SCREENS) {
            auto ui = Build(game, screen, 0.3f);
            CHECK(InsideScreen(ui, screen));
            CHECK(Count(ui, UiTag::Reel) == 3);
            CheckText(ui);
            CheckMapSlot(game, ui, screen);
        }
        SeedSearchResult r = FindSeed(game.GetResolveConfig(), map, DurationWindow{0.001f, 3600.0f},
                                      game.GetResolveSeed(), 1, 60.0);
        CHECK(game.OnRaceResolved(r, game.GetResolveGeneration()));
        for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
        CHECK(game.GetPhase() == GamePhase::Result);
        CHECK(!game.GetNews().empty());
        for (const std::string& line : game.GetNews()) CHECK(AllGlyphs(line));
        for (const glm::vec2& screen : SCREENS) {
            auto ui = Build(game, screen);
            CHECK(InsideScreen(ui, screen));
            CheckVictoryFocus(game, screen, ui); // com jornal: painel mais alto
            CheckText(ui);
        }
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    for (const glm::vec2& screen : SCREENS) {
        auto ui = Build(game, screen);
        CHECK(InsideScreen(ui, screen));
        CHECK(Count(ui, UiTag::Panel) == 1);
        CHECK(!ui.mapSlot.has_value());
        CHECK(VictoryFocusRect(game, screen).halfSize.x == 0.0f); // fora do resultado: vazio
        CheckText(ui);
    }

    // Textos fixos do catálogo também existem na fonte
    for (int i = 0; i < ACTION_COUNT; ++i) {
        CHECK(AllGlyphs(GetActionInfo(static_cast<Action>(i)).name));
        CHECK(AllGlyphs(GetActionInfo(static_cast<Action>(i)).effect));
    }
}

void TestHudPixelSize()
{
    CHECK(HudPixelSize({1024, 768}) == 5.0f);
    CHECK(HudPixelSize({400, 100}) == 2.0f);  // mínimo pela altura
    CHECK(HudPixelSize({100, 100}) == 1.0f);  // janela minúscula: limitado pela largura
    CHECK(HudPixelSize({640, 1000}) == 4.0f); // estreita e alta: a largura manda
    CHECK(HudPixelSize({3840, 2160}) == 14.0f);
}

void TestMarqueeBulbs()
{
    bool inRange = true, periodic = true, everyThird = true;
    float spread = 0.0f;
    for (float t = 0.0f; t < 3.0f; t += 0.037f) {
        for (int i = 0; i < 12; ++i) {
            const float v = MarqueeBulb(t, i);
            inRange &= v >= 0.0f && v <= 1.0f;
            periodic &= std::abs(v - MarqueeBulb(t + 1.0f / 1.5f, i)) < 1e-3f; // período = 1/velocidade
            everyThird &= std::abs(v - MarqueeBulb(t, i + 3)) < 1e-3f;          // padrão se repete a cada 3
            spread = std::max(spread, std::abs(v - MarqueeBulb(t, i + 1)));
        }
    }
    CHECK(inRange);
    CHECK(periodic);
    CHECK(everyThird);
    CHECK(spread > 0.8f); // vizinhas bem diferentes: a luz "corre"
}

// Cadastro, troca de vez e temporada com vários jogadores (nomes no limite de tamanho)
void TestMultiplayerScreens()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base;
    base.countdown = 0.0f;
    Game game(base, map, 200);

    // Cadastro vazio, com mensagem, cheio
    for (const glm::vec2& screen : SCREENS) {
        auto lobby = Build(game, screen);
        CHECK(InsideScreen(lobby, screen));
        CHECK(Count(lobby, UiTag::Panel) == 1 && Count(lobby, UiTag::Highlight) == 1 && Count(lobby, UiTag::Cursor) == 1);
        CHECK(HasText(lobby, "RATS"));
        CheckText(lobby);
    }
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(AllGlyphs(game.GetMessage()));
    const std::vector<std::string> names = {"MMMMMMMMMM", "WWWWWWWWWW", "ANA", "BIA", "CAIO", "DUDA"};
    for (const std::string& n : names) {
        for (char ch : n) game.TypeChar(static_cast<unsigned char>(ch));
        // O cursor anda junto com o texto digitado e não sai da linha destacada
        for (const glm::vec2& screen : SCREENS) {
            auto lobby = Build(game, screen);
            CHECK(InsideScreen(lobby, screen));
            Rect hl = Bounds(lobby, UiTag::Highlight), cur = Bounds(lobby, UiTag::Cursor);
            CHECK(cur.Max().x <= hl.Max().x + 1e-3f && cur.Min().y >= hl.Min().y - 1e-3f);
            CheckText(lobby);
        }
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(!game.TypeChar('x'));
    CHECK(AllGlyphs(game.GetMessage()));
    for (const glm::vec2& screen : SCREENS) {
        auto full = Build(game, screen);
        CHECK(InsideScreen(full, screen));
        CHECK(Count(full, UiTag::Highlight) == 0 && Count(full, UiTag::Cursor) == 0); // sem linha de digitação
        CheckText(full);
    }
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.PlayerCount() == MAX_PLAYERS);
    for (int p = 0; p < game.PlayerCount(); ++p) CHECK(AllGlyphs(game.GetPlayerName(p)));

    for (int race = 1; race <= 3; ++race) {
        CHECK(game.OnPlanReady(MakePlan(game, 60u + static_cast<std::uint32_t>(race)), game.GetPlanGeneration()));
        for (int turn = 0; turn < game.PlayerCount(); ++turn) {
            CHECK(game.GetPhase() == GamePhase::Handoff);
            for (const glm::vec2& screen : SCREENS) {
                auto hand = Build(game, screen);
                CHECK(InsideScreen(hand, screen));
                CHECK(Count(hand, UiTag::Panel) == 1);
                CheckText(hand);
            }
            CHECK(game.Handle(GameInput::Confirm));
            // Um patrocínio por jogador para o placar ter números diferentes
            while (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind != MenuKind::Sponsor)
                game.Handle(GameInput::SelectNext);
            for (int i = 0; i < turn; ++i) game.Handle(GameInput::StakeUp);
            game.Handle(GameInput::Confirm);
            CHECK(AllGlyphs(game.GetMessage()));
            for (const glm::vec2& screen : SCREENS) {
                auto back = Build(game, screen);
                CHECK(InsideScreen(back, screen));
                CHECK(Count(back, UiTag::Swatch) == 6 && Count(back, UiTag::Highlight) == 2);
                CheckText(back);
                CheckMapSlot(game, back, screen);
            }
            while (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind != MenuKind::ToBetting)
                game.Handle(GameInput::SelectNext);
            CHECK(game.Handle(GameInput::Confirm));
            for (int i = 0; i < 40; ++i) game.Handle(GameInput::StakeUp); // valores grandes: selos largos
            for (const glm::vec2& screen : SCREENS) {
                auto bet = Build(game, screen);
                CHECK(InsideScreen(bet, screen));
                CHECK(Count(bet, UiTag::Swatch) == 6 && Count(bet, UiTag::Highlight) == 1);
                CheckText(bet);
            }
            CHECK(game.Handle(GameInput::Confirm));
        }
        if (game.GetPhase() == GamePhase::Resolving) {
            SeedSearchResult r = FindSeed(game.GetResolveConfig(), map, DurationWindow{0.001f, 3600.0f},
                                          game.GetResolveSeed(), 1, 60.0);
            CHECK(game.OnRaceResolved(r, game.GetResolveGeneration()));
        }
        CHECK(game.GetPhase() == GamePhase::Racing);
        game.Update(0.01f);
        for (const glm::vec2& screen : SCREENS) {
            auto racing = Build(game, screen);
            CHECK(InsideScreen(racing, screen));
            CHECK(Count(racing, UiTag::Swatch) == game.PlayerCount()); // um selo por jogador
            CheckText(racing);
            Rect timer = Bounds(racing, UiTag::Timer);
            for (const UiItem& r : racing.items) {
                if (r.tag != UiTag::Timer) CHECK(!Overlaps(r.rect, timer));
            }
        }
        for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
        CHECK(game.GetPhase() == GamePhase::Result);
        for (const std::string& line : game.GetNews()) CHECK(AllGlyphs(line));
        for (const glm::vec2& screen : SCREENS) {
            auto result = Build(game, screen);
            CHECK(InsideScreen(result, screen));
            CHECK(Count(result, UiTag::Swatch) == 1); // só o vencedor no banner (sem selos de aposta)
            CheckVictoryFocus(game, screen, result);
            CheckText(result);
        }
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    for (const glm::vec2& screen : SCREENS) {
        auto ui = Build(game, screen);
        CHECK(InsideScreen(ui, screen));
        CHECK(Count(ui, UiTag::Panel) == 1 && Count(ui, UiTag::Highlight) >= 1); // líder destacado
        CheckText(ui);
    }
    // De volta ao cadastro com todos os nomes
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Lobby);
    for (const glm::vec2& screen : SCREENS) CHECK(InsideScreen(Build(game, screen), screen));
}

} // namespace

int main()
{
    std::string error;
    if (!g_fonts.Load("assets/fonts", error)) {
        std::fprintf(stderr, "fontes: %s\n", error.c_str());
        CHECK(false);
        return TestSummary("UiTest");
    }
    TestAllPhases();
    TestResolvingAndSeasonOver();
    TestHudPixelSize();
    TestMarqueeBulbs();
    TestMultiplayerScreens();
    return TestSummary("UiTest");
}
