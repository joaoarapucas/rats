// Testes do layout da interface (pixels de tela, sem OpenGL).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Game.h"
#include "HudText.h"
#include "SeedFinder.h"
#include "TestCheck.h"
#include "Ui.h"

namespace {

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

int Count(const std::vector<UiRect>& ui, UiTag tag)
{
    int n = 0;
    for (const UiRect& r : ui) n += r.tag == tag;
    return n;
}

// Todo texto que o jogo mostra precisa existir na fonte do HUD
bool AllGlyphs(const std::string& text)
{
    for (char ch : text)
        if (ch != ' ' && !hud::HasGlyph(ch)) return false;
    return true;
}

bool InsideScreen(const std::vector<UiRect>& ui, const glm::vec2& screen)
{
    for (const UiRect& r : ui) {
        if (r.rect.Min().x < -1e-3f || r.rect.Min().y < -1e-3f || r.rect.Max().x > screen.x + 1e-3f ||
            r.rect.Max().y > screen.y + 1e-3f)
            return false;
    }
    return true;
}

// Bounding box de todos os retângulos com a tag
Rect Bounds(const std::vector<UiRect>& ui, UiTag tag)
{
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const UiRect& r : ui) {
        if (r.tag != tag) continue;
        lo = glm::min(lo, r.rect.Min());
        hi = glm::max(hi, r.rect.Max());
    }
    return {(lo + hi) * 0.5f, (hi - lo) * 0.5f};
}

const glm::vec2 SCREENS[] = {{1024, 768}, {1920, 1080}, {800, 600}, {640, 1000}, {3840, 2160}, {500, 400}};

void TestAllPhases()
{
    TileMap map = MustLoad("maps/dvd.txt");
    for (int rats : {1, 6, 8}) {
        RaceConfig base;
        base.ratCount = rats;
        base.countdown = 0.5f;
        Game game(base, map, 100);

        for (const glm::vec2& screen : SCREENS) {
            // Preparing: painel + barra de progresso proporcional
            auto prep = BuildScreenUi(game, screen, 0.5f);
            CHECK(InsideScreen(prep, screen));
            CHECK(Count(prep, UiTag::BarFill) == 1 && Count(prep, UiTag::BarBack) == 1);
            Rect back = Bounds(prep, UiTag::BarBack), fill = Bounds(prep, UiTag::BarFill);
            CHECK(std::abs(fill.halfSize.x - back.halfSize.x * 0.5f) < 1.0f);
            CHECK(Count(BuildScreenUi(game, screen, 0.0f), UiTag::BarFill) == 0); // barra vazia
            CHECK(InsideScreen(BuildScreenUi(game, screen, 7.0f), screen));       // progresso fora da faixa
        }

        CHECK(game.OnPlanReady(MakePlan(game, 5u), game.GetPlanGeneration()));
        CHECK(game.GetPhase() == GamePhase::Backstage);
        // Bastidores: um quadrado por rato, duas linhas destacadas (rato e item)
        for (const glm::vec2& screen : SCREENS) {
            for (int row = 0; row < static_cast<int>(BackstageMenu().size()); ++row) {
                auto back = BuildScreenUi(game, screen, 0.0f);
                CHECK(InsideScreen(back, screen));
                CHECK(Count(back, UiTag::Swatch) == rats);
                CHECK(Count(back, UiTag::Highlight) == 2);
                CHECK(Count(back, UiTag::Cursor) > 0);
                CHECK(AllGlyphs(game.MenuBlockReason(row)));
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
        CHECK(game.GetSeason().GetRoster()[0].sponsored == affordable);
        CHECK(affordable || rats == 1);
        for (const glm::vec2& screen : SCREENS) {
            auto back = BuildScreenUi(game, screen, 0.0f);
            CHECK(InsideScreen(back, screen));
            if (affordable) CHECK(Count(back, UiTag::Marker) >= 1); // guarda conhecida também marca
        }
        while (BackstageMenu()[static_cast<std::size_t>(game.GetMenuRow())].kind != MenuKind::ToBetting)
            game.Handle(GameInput::SelectNext);
        CHECK(game.Handle(GameInput::Confirm));
        CHECK(game.GetPhase() == GamePhase::Betting);

        for (const glm::vec2& screen : SCREENS) {
            for (int sel = 0; sel < rats; ++sel) {
                auto bet = BuildScreenUi(game, screen, 0.0f);
                CHECK(InsideScreen(bet, screen));
                CHECK(Count(bet, UiTag::Swatch) == rats);       // um quadrado por rato
                CHECK(Count(bet, UiTag::BarBack) == rats);      // uma barra de velocidade por rato
                CHECK(Count(bet, UiTag::Highlight) == 1);       // uma linha destacada
                CHECK(Count(bet, UiTag::Cursor) > 0);           // cursor desenhado
                // Cursor dentro da linha destacada
                Rect hl = Bounds(bet, UiTag::Highlight), cur = Bounds(bet, UiTag::Cursor);
                CHECK(cur.Min().y >= hl.Min().y - 1e-3f && cur.Max().y <= hl.Max().y + 1e-3f);
                game.Handle(GameInput::SelectNext);
            }
        }

        CHECK(game.Handle(GameInput::Confirm));
        game.Update(0.1f);
        for (const glm::vec2& screen : SCREENS) {
            auto racing = BuildScreenUi(game, screen, 0.0f);
            CHECK(InsideScreen(racing, screen));
            CHECK(Count(racing, UiTag::Timer) > 0);
            CHECK(Count(racing, UiTag::Swatch) == 1); // cor apostada
            // Cronômetro no canto superior direito, selo da aposta no esquerdo, sem se tocar
            Rect timer = Bounds(racing, UiTag::Timer);
            CHECK(timer.center.x > screen.x * 0.5f && timer.center.y > screen.y * 0.5f);
            for (const UiRect& r : racing) {
                if (r.tag != UiTag::Timer) CHECK(!Overlaps(r.rect, timer));
            }
        }

        for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
        CHECK(game.GetPhase() == GamePhase::Result);
        for (const std::string& line : game.GetNews()) CHECK(AllGlyphs(line));
        for (const glm::vec2& screen : SCREENS) {
            auto result = BuildScreenUi(game, screen, 0.0f);
            CHECK(InsideScreen(result, screen));
            CHECK(Count(result, UiTag::Swatch) == 2); // selo da aposta + vencedor no banner
            Rect timer = Bounds(result, UiTag::Timer);
            bool clear = true;
            for (const UiRect& r : result) {
                if (r.tag != UiTag::Timer) clear &= !Overlaps(r.rect, timer);
            }
            // Em telas razoáveis o banner central não encosta no cronômetro
            if (screen.x >= 800.0f) CHECK(clear);
        }
    }

    // Janela minimizada: nada
    TileMap map2 = MustLoad("maps/dvd.txt");
    Game game(RaceConfig{}, map2, 100);
    CHECK(BuildScreenUi(game, {0.0f, 0.0f}, 0.0f).empty());
}

// Joga a temporada inteira passando por Resolving, Result com jornal e SeasonOver
void TestResolvingAndSeasonOver()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base;
    base.countdown = 0.0f;
    Game game(base, map, 200);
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
            auto ui = BuildScreenUi(game, screen, 0.3f);
            CHECK(InsideScreen(ui, screen));
            CHECK(Count(ui, UiTag::BarBack) == 1 && Count(ui, UiTag::BarFill) == 1);
        }
        SeedSearchResult r = FindSeed(game.GetResolveConfig(), map, DurationWindow{0.001f, 3600.0f},
                                      game.GetResolveSeed(), 1, 60.0);
        CHECK(game.OnRaceResolved(r, game.GetResolveGeneration()));
        for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
        CHECK(game.GetPhase() == GamePhase::Result);
        CHECK(!game.GetNews().empty());
        for (const std::string& line : game.GetNews()) CHECK(AllGlyphs(line));
        for (const glm::vec2& screen : SCREENS) CHECK(InsideScreen(BuildScreenUi(game, screen, 0.0f), screen));
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    for (const glm::vec2& screen : SCREENS) {
        auto ui = BuildScreenUi(game, screen, 0.0f);
        CHECK(InsideScreen(ui, screen));
        CHECK(Count(ui, UiTag::Panel) == 1);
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

} // namespace

int main()
{
    TestAllPhases();
    TestResolvingAndSeasonOver();
    TestHudPixelSize();
    return TestSummary("UiTest");
}
