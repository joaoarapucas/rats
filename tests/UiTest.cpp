// Testes do layout da interface (pixels de tela, sem OpenGL).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Game.h"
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

RacePlan MakePlan(const RaceConfig& base, const TileMap& map, std::uint32_t seed)
{
    RacePlan plan;
    for (int i = 0; i < base.ratCount; ++i) plan.speedFactors.push_back(0.85f + 0.05f * static_cast<float>(i));
    plan.odds = ComputeOdds(std::vector<int>(static_cast<std::size_t>(base.ratCount), 3), 0.05f);
    plan.odds.odds[0] = 123.45f; // odd longa: texto mais largo
    plan.raceSeed = seed;
    SimulationResult sim = SimulateRace(plan.MakeRaceConfig(base), map, seed, 3600.0f);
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

        CHECK(game.OnPlanReady(MakePlan(base, map, 5u), game.GetPlanGeneration()));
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
    TestHudPixelSize();
    return TestSummary("UiTest");
}
