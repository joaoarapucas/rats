// Testes do planejamento de corrida (stats, odds por Monte Carlo, corrida sorteada).
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "RacePlanner.h"
#include "SeedFinder.h"
#include "TestCheck.h"

namespace {

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

bool SamePlan(const RacePlan& a, const RacePlan& b)
{
    return a.speedFactors == b.speedFactors && a.odds.wins == b.odds.wins && a.odds.odds == b.odds.odds &&
           a.raceSeed == b.raceSeed && a.predictedDuration == b.predictedDuration &&
           a.predictedWinner == b.predictedWinner && a.attempts == b.attempts && a.accepted == b.accepted;
}

void TestDeterministicAcrossThreadCounts()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    const DurationWindow window{90.0f, 150.0f};
    PlanOptions opt;
    opt.targetSamples = 40;
    opt.timeBudget = 600.0; // sem corte por tempo: só assim o resultado é exato
    opt.threads = 1;
    RacePlan single = PlanRace(c, map, window, 77u, opt);
    opt.threads = 16;
    RacePlan many = PlanRace(c, map, window, 77u, opt);
    opt.threads = 5;
    RacePlan odd = PlanRace(c, map, window, 77u, opt);
    CHECK(SamePlan(single, many));
    CHECK(SamePlan(single, odd));
    CHECK(single.accepted == 40);
    CHECK(single.inWindow && !single.cancelled);

    // Outra seed de planejamento muda os stats
    RacePlan other = PlanRace(c, map, window, 78u, opt);
    CHECK(other.speedFactors != single.speedFactors);
}

void TestPlanContents()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    const DurationWindow window{90.0f, 150.0f};
    PlanOptions opt;
    opt.targetSamples = 60;
    opt.timeBudget = 600.0;
    std::atomic<int> progress(-1);
    RacePlan plan = PlanRace(c, map, window, 5u, opt, &progress);

    CHECK(plan.speedFactors.size() == static_cast<std::size_t>(c.ratCount));
    for (float f : plan.speedFactors) CHECK(f >= 1.0f - opt.speedSpread && f <= 1.0f + opt.speedSpread);
    CHECK(plan.accepted == 60);
    CHECK(progress.load() == 60);
    CHECK(plan.odds.samples == 60);
    CHECK(plan.attempts >= 60);
    int total = 0;
    for (int w : plan.odds.wins) total += w;
    CHECK(total == 60);

    // A corrida sorteada termina na faixa e a simulação dela bate com a previsão
    CHECK(plan.inWindow && plan.predictionValid);
    CHECK(window.Contains(plan.predictedDuration));
    RaceConfig live = plan.MakeRaceConfig(c);
    CHECK(live.seed == plan.raceSeed && live.speedFactors == plan.speedFactors);
    CHECK(live.Validate(map).empty());
    SimulationResult sim = SimulateRace(live, map, plan.raceSeed, 3600.0f);
    CHECK(sim.finished && sim.duration == plan.predictedDuration && sim.winner == plan.predictedWinner);

    // E a corrida exibida (com contagem e frames variáveis) também
    Race race(live, map);
    float dt = 0.016f;
    for (int i = 0; i < 2000000 && race.GetPhase() != RacePhase::Finished; ++i) {
        race.Update(dt);
        dt = (dt > 0.03f) ? 0.007f : dt + 0.0031f;
    }
    CHECK(race.GetWinner() == plan.predictedWinner && race.GetElapsed() == plan.predictedDuration);
}

void TestFasterRatIsFavourite()
{
    // Sem colisões entre ratos que atrapalhem a leitura: arena vazia, 2 ratos,
    // um 30% mais rápido. O planejador sorteia os fatores, então testamos o
    // efeito via config fixa: simulamos à mão com SimulateRace e ComputeOdds.
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig c;
    c.ratCount = 2;
    c.speedFactors = {1.3f, 0.7f};
    std::vector<int> wins(2, 0);
    for (std::uint32_t s = 1; s <= 300; ++s) {
        SimulationResult r = SimulateRace(c, map, s, 600.0f);
        if (r.finished) ++wins[static_cast<std::size_t>(r.winner)];
    }
    OddsTable odds = ComputeOdds(wins, 0.05f);
    std::printf("  dvd 1.3 x 0.7: vitorias %d x %d, odds %.2f x %.2f\n", wins[0], wins[1], odds.odds[0], odds.odds[1]);
    // Corrida de primeira passagem: a chance de vencer é ~ proporcional à velocidade
    // (1.3 / (1.3 + 0.7) = 65%), não "o rápido sempre ganha"
    CHECK(wins[0] > wins[1] * 1.4);
    CHECK(odds.odds[0] < odds.odds[1]);

    // No planejador: o rato mais rápido do sorteio tende a ter a menor odd
    PlanOptions opt;
    opt.targetSamples = 150;
    opt.speedSpread = 0.3f;
    opt.timeBudget = 600.0;
    RaceConfig base;
    // No planejador: somando vários planos, o mais rápido de cada sorteio recebe
    // bem mais probabilidade que o mais lento
    double fastSum = 0.0, slowSum = 0.0;
    const int PLANS = 12;
    for (std::uint32_t s = 1; s <= PLANS; ++s) {
        RacePlan p = PlanRace(base, map, DurationWindow{5.0f, 20.0f}, s, opt);
        std::size_t fastest = 0, slowest = 0;
        for (std::size_t i = 1; i < p.speedFactors.size(); ++i) {
            if (p.speedFactors[i] > p.speedFactors[fastest]) fastest = i;
            if (p.speedFactors[i] < p.speedFactors[slowest]) slowest = i;
        }
        fastSum += p.odds.probability[fastest];
        slowSum += p.odds.probability[slowest];
    }
    std::printf("  dvd spread 0.3: prob. media do mais rapido %.3f, do mais lento %.3f\n", fastSum / PLANS,
                slowSum / PLANS);
    CHECK(fastSum > slowSum * 1.3);
}

void TestCancel()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    PlanOptions opt;
    opt.targetSamples = 100000;
    opt.maxAttempts = 1000000;
    opt.timeBudget = 600.0;
    std::atomic<bool> cancel(false);
    const auto start = std::chrono::steady_clock::now();
    std::thread canceller([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        cancel = true;
    });
    RacePlan plan = PlanRace(c, map, DurationWindow{90.0f, 150.0f}, 1u, opt, nullptr, &cancel);
    canceller.join();
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(plan.cancelled);
    CHECK(elapsed < 2.0); // 200 ms + no máximo uma simulação por thread

    // Já cancelado antes de começar
    std::atomic<bool> pre(true);
    RacePlan none = PlanRace(c, map, DurationWindow{90.0f, 150.0f}, 1u, opt, nullptr, &pre);
    CHECK(none.cancelled);
}

void TestTimeBudgetAndFallback()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    PlanOptions opt;
    opt.targetSamples = 100000;
    opt.maxAttempts = 1000000;
    opt.timeBudget = 0.3;
    const auto start = std::chrono::steady_clock::now();
    RacePlan plan = PlanRace(c, map, DurationWindow{90.0f, 150.0f}, 1u, opt);
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(elapsed < 3.0);
    CHECK(plan.accepted < 100000);
    CHECK(plan.inWindow); // com 16 threads, 0.3 s já acha alguma

    // Faixa impossível: nenhuma aceita, odds iguais, corrida = melhor esforço
    PlanOptions few;
    few.maxAttempts = 32;
    few.timeBudget = 600.0;
    RacePlan none = PlanRace(c, map, DurationWindow{0.5f, 1.0f}, 3u, few);
    CHECK(none.accepted == 0 && !none.inWindow && !none.predictionValid);
    CHECK(none.attempts == 32);
    for (float o : none.odds.odds) CHECK(o == none.odds.odds[0]);
}

// Calibração: as odds precisam prever o vencedor real. Em vários planos, o
// número de vitórias do favorito fica perto da soma das probabilidades
// estimadas para ele (tolerância de 3 desvios-padrão de uma soma de Bernoullis).
void TestCalibration()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig c;
    PlanOptions opt;
    opt.targetSamples = 150;
    opt.speedSpread = 0.15f;
    opt.timeBudget = 600.0;
    const DurationWindow window{5.0f, 20.0f};

    const int PLANS = 200;
    double expected = 0.0, variance = 0.0;
    int favouriteWins = 0;
    for (std::uint32_t s = 1000; s < 1000u + PLANS; ++s) {
        RacePlan p = PlanRace(c, map, window, s, opt);
        std::size_t fav = 0;
        for (std::size_t i = 1; i < p.odds.probability.size(); ++i)
            if (p.odds.probability[i] > p.odds.probability[fav]) fav = i;
        double prob = p.odds.probability[fav];
        expected += prob;
        variance += prob * (1.0 - prob);
        favouriteWins += p.predictedWinner == static_cast<int>(fav);
    }
    const double sigma = std::sqrt(variance);
    std::printf("  calibracao dvd: favorito venceu %d de %d (previsto %.1f +- %.1f)\n", favouriteWins, PLANS,
                expected, sigma);
    CHECK(std::fabs(favouriteWins - expected) <= 3.0 * sigma);
}

} // namespace

int main()
{
    TestDeterministicAcrossThreadCounts();
    TestPlanContents();
    TestFasterRatIsFavourite();
    TestCancel();
    TestTimeBudgetAndFallback();
    TestCalibration();
    return TestSummary("RacePlannerTest");
}
