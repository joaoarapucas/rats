#include "SeedFinder.h"

#include <chrono>

SimulationResult SimulateRace(const RaceConfig& config, const TileMap& map, std::uint32_t seed, float limit)
{
    RaceConfig cfg = config;
    cfg.countdown = 0.0f;
    cfg.seed = seed;
    Race race(cfg, map);

    while (race.GetPhase() == RacePhase::Running && race.GetElapsed() <= limit) race.Step(cfg.fixedTimeStep);

    SimulationResult result;
    result.finished = race.GetPhase() == RacePhase::Finished;
    result.duration = race.GetElapsed();
    result.winner = race.GetWinner();
    return result;
}

SeedSearchResult FindSeed(const RaceConfig& config, const TileMap& map, const DurationWindow& window,
                          std::uint32_t firstSeed, int maxAttempts, double timeBudgetSeconds)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    if (maxAttempts < 1) maxAttempts = 1;

    SeedSearchResult best;
    bool haveBest = false;

    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        // Sem sobreposição de seeds: o incremento dá a volta em 2^32 naturalmente
        const std::uint32_t seed = firstSeed + static_cast<std::uint32_t>(attempt);
        const SimulationResult sim = SimulateRace(config, map, seed, window.max);

        SeedSearchResult candidate;
        candidate.seed = seed;
        candidate.duration = sim.duration;
        candidate.winner = sim.winner;
        candidate.attempts = attempt + 1;
        candidate.finished = sim.finished;
        candidate.inWindow = sim.finished && window.Contains(sim.duration);

        if (candidate.inWindow) return candidate;

        // Uma candidata terminada sempre vence uma abortada; entre terminadas, a mais próxima
        bool better = !haveBest || (candidate.finished && !best.finished) ||
                      (candidate.finished == best.finished && candidate.finished &&
                       window.Distance(candidate.duration) < window.Distance(best.duration));
        if (better) {
            best = candidate;
            haveBest = true;
        }
        best.attempts = attempt + 1;

        const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        if (elapsed >= timeBudgetSeconds) break;
    }
    return best;
}
