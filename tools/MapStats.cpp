// Estatísticas de imprevisibilidade dos mapas (sem OpenGL).
//
// Para cada mapa, simula corridas com elencos sorteados (como numa temporada) e
// mede o quanto o resultado já está decidido no meio do caminho:
//   - duração mediana e fração dentro da faixa do cabeçalho;
//   - "líder vence": chance de o rato mais perto do queijo (distância pela grade,
//     GoalDistances) em 25%, 50% e 75% da corrida ser o vencedor;
//   - "mais rápido vence": chance de vencer o rato de maior velocidade;
//   - trocas de liderança por corrida (amostradas a cada 0,5 s).
// Com 6 ratos, um resultado totalmente aleatório daria ~17% nas duas chances.
//
// Uso: rats_mapstats [--samples N] [mapa.txt ...]   (sem mapas: todos de maps/)
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "MapCatalog.h"
#include "Race.h"
#include "Roster.h"
#include "TileMap.h"

namespace {

constexpr float LIMIT = 900.0f;       // segundos simulados por corrida, no máximo
constexpr float SAMPLE_EVERY = 0.5f;  // segundos entre amostras de liderança

int Leader(const Race& race, const TileMap& map, const std::vector<int>& dist)
{
    int best = -1, bestDistance = 0;
    const auto& rats = race.GetRats();
    for (std::size_t i = 0; i < rats.size(); ++i) {
        const glm::ivec2 c = map.CellAt(rats[i].position);
        if (c.x < 0 || c.y < 0 || c.x >= map.width || c.y >= map.height) continue;
        const int d = dist[static_cast<std::size_t>(c.y * map.width + c.x)];
        if (d >= 0 && (best < 0 || d < bestDistance)) {
            best = static_cast<int>(i);
            bestDistance = d;
        }
    }
    return best;
}

void Analyze(const std::string& path, int samples)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) {
        std::fprintf(stderr, "%s: %s\n", path.c_str(), error.c_str());
        return;
    }
    const std::vector<int> dist = GoalDistances(map);

    std::vector<float> durations;
    int finished = 0, inWindow = 0, fastestWins = 0, changes = 0;
    int leaderWins[3] = {0, 0, 0};
    for (int s = 0; s < samples; ++s) {
        const std::vector<RosterRat> roster = GenerateRoster(6, static_cast<std::uint32_t>(500 + s));
        RaceConfig cfg = RosterConfig(RaceConfig{}, roster, map);
        cfg.countdown = 0.0f;
        cfg.seed = static_cast<std::uint32_t>(9000 + s * 7);
        if (!cfg.Validate(map).empty()) continue;
        Race race(cfg, map);

        std::vector<int> leaders;
        float nextSample = 0.0f;
        while (race.GetPhase() == RacePhase::Running && race.GetElapsed() <= LIMIT) {
            if (race.GetElapsed() >= nextSample) {
                leaders.push_back(Leader(race, map, dist));
                nextSample += SAMPLE_EVERY;
            }
            race.Step(cfg.fixedTimeStep);
        }
        if (race.GetPhase() != RacePhase::Finished) continue;
        ++finished;
        const float duration = race.GetElapsed();
        const int winner = race.GetWinner();
        durations.push_back(duration);
        inWindow += map.duration.Contains(duration) ? 1 : 0;

        const float fractions[3] = {0.25f, 0.5f, 0.75f};
        for (int k = 0; k < 3; ++k) {
            const std::size_t idx = std::min(leaders.size() - 1,
                                             static_cast<std::size_t>(fractions[k] * duration / SAMPLE_EVERY));
            leaderWins[k] += leaders[idx] == winner ? 1 : 0;
        }
        for (std::size_t i = 1; i < leaders.size(); ++i) changes += leaders[i] != leaders[i - 1] ? 1 : 0;

        int fastest = 0;
        for (int i = 1; i < cfg.ratCount; ++i)
            if (cfg.speedFactors[static_cast<std::size_t>(i)] > cfg.speedFactors[static_cast<std::size_t>(fastest)])
                fastest = i;
        fastestWins += fastest == winner ? 1 : 0;
    }
    if (finished == 0) {
        std::printf("%-24s nenhuma corrida terminou\n", path.c_str());
        return;
    }
    std::sort(durations.begin(), durations.end());
    const float n = static_cast<float>(finished);
    std::printf("%-24s %-8s med %6.1f s  faixa %3.0f%%  lider vence 25/50/75%%: %3.0f%% %3.0f%% %3.0f%%  "
                "rapido vence %3.0f%%  trocas %4.1f  (%d/%d terminaram)\n",
                path.c_str(), DifficultyName(map.difficulty), durations[durations.size() / 2],
                100.0f * static_cast<float>(inWindow) / n, 100.0f * static_cast<float>(leaderWins[0]) / n,
                100.0f * static_cast<float>(leaderWins[1]) / n, 100.0f * static_cast<float>(leaderWins[2]) / n,
                100.0f * static_cast<float>(fastestWins) / n, static_cast<float>(changes) / n, finished, samples);
    std::fflush(stdout);
}

} // namespace

int main(int argc, char** argv)
{
    int samples = 80;
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--samples") == 0 && i + 1 < argc) {
            samples = std::max(1, std::atoi(argv[++i]));
        } else {
            paths.emplace_back(argv[i]);
        }
    }
    if (paths.empty()) {
        for (const MapEntry& entry : ListMaps("maps", nullptr))
            if (!IsTemplateMap(entry.path)) paths.push_back(entry.path);
    }
    for (const std::string& path : paths) Analyze(path, samples);
    return 0;
}
