#include "RacePlanner.h"

#include <algorithm>
#include <chrono>
#include <random>
#include <thread>

#include "SeedFinder.h"

RaceConfig RacePlan::MakeRaceConfig(const RaceConfig& base) const
{
    RaceConfig cfg = base;
    cfg.speedFactors = speedFactors;
    cfg.seed = raceSeed;
    return cfg;
}

RacePlan PlanRace(const RaceConfig& config, const TileMap& map, const DurationWindow& window,
                  std::uint32_t planSeed, const PlanOptions& options, std::atomic<int>* progress,
                  const std::atomic<bool>* cancel)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();

    RacePlan plan;
    std::mt19937 rng(planSeed);
    if (static_cast<int>(config.speedFactors.size()) == config.ratCount) plan.speedFactors = config.speedFactors;
    else plan.speedFactors = RollSpeedFactors(config.ratCount, options.speedSpread, rng);
    const std::uint32_t baseSeed = static_cast<std::uint32_t>(rng());

    RaceConfig cfg = config;
    cfg.speedFactors = plan.speedFactors;
    cfg.countdown = 0.0f;

    const int target = std::max(1, options.targetSamples);
    const int maxAttempts = std::max(1, options.maxAttempts);
    int threadCount = options.threads > 0 ? options.threads : static_cast<int>(std::thread::hardware_concurrency());
    threadCount = std::max(1, threadCount);
    const int batchSize = threadCount * 8;

    auto cancelled = [&] { return cancel && cancel->load(std::memory_order_relaxed); };

    std::vector<SimulationResult> results;
    std::vector<int> accepted; // índices das amostras aceitas, em ordem
    int processed = 0;
    if (progress) progress->store(0);

    while (static_cast<int>(accepted.size()) < target && processed < maxAttempts) {
        const int batchEnd = std::min(processed + batchSize, maxAttempts);
        results.resize(static_cast<std::size_t>(batchEnd));

        // Cada worker pega o próximo índice e grava no seu lugar: o conteúdo de
        // `results` não depende da ordem em que as threads terminam.
        std::atomic<int> next(processed);
        auto worker = [&] {
            for (int i = next.fetch_add(1); i < batchEnd; i = next.fetch_add(1)) {
                if (cancelled()) return;
                results[static_cast<std::size_t>(i)] =
                    SimulateRace(cfg, map, baseSeed + static_cast<std::uint32_t>(i), window.max);
            }
        };
        std::vector<std::thread> pool;
        for (int t = 1; t < threadCount; ++t) pool.emplace_back(worker);
        worker();
        for (std::thread& th : pool) th.join();

        if (cancelled()) {
            plan.cancelled = true;
            return plan;
        }

        // Varredura em ordem de índice: as aceitas são sempre as N primeiras na faixa
        for (int i = processed; i < batchEnd; ++i) {
            const SimulationResult& r = results[static_cast<std::size_t>(i)];
            if (r.finished && window.Contains(r.duration)) {
                accepted.push_back(i);
                if (static_cast<int>(accepted.size()) == target) {
                    plan.attempts = i + 1;
                    break;
                }
            }
        }
        processed = batchEnd;
        if (static_cast<int>(accepted.size()) < target) plan.attempts = processed;
        if (progress) progress->store(static_cast<int>(accepted.size()));

        if (std::chrono::duration<double>(Clock::now() - start).count() >= options.timeBudget) break;
    }

    plan.accepted = static_cast<int>(accepted.size());
    std::vector<int> wins(static_cast<std::size_t>(config.ratCount), 0);
    for (int idx : accepted) {
        int w = results[static_cast<std::size_t>(idx)].winner;
        plan.acceptedWinners.push_back(w);
        if (w >= 0 && w < config.ratCount) ++wins[static_cast<std::size_t>(w)];
    }
    plan.odds = ComputeOdds(wins, options.houseEdge);

    int chosen = 0;
    if (!accepted.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0, accepted.size() - 1);
        chosen = accepted[pick(rng)];
        plan.inWindow = true;
    } else {
        // Melhor esforço: a terminada mais próxima da faixa; se nenhuma terminou, a primeira
        bool haveFinished = false;
        for (int i = 0; i < plan.attempts; ++i) {
            const SimulationResult& r = results[static_cast<std::size_t>(i)];
            if (!r.finished) continue;
            if (!haveFinished ||
                window.Distance(r.duration) < window.Distance(results[static_cast<std::size_t>(chosen)].duration)) {
                chosen = i;
                haveFinished = true;
            }
        }
    }

    const SimulationResult& race = results[static_cast<std::size_t>(chosen)];
    plan.raceSeed = baseSeed + static_cast<std::uint32_t>(chosen);
    plan.predictionValid = race.finished;
    plan.predictedDuration = race.duration;
    plan.predictedWinner = race.winner;
    return plan;
}
