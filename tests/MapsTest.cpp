// Testes dos mapas distribuídos em maps/: cada arquivo precisa ser jogável e
// estar na categoria certa. Roda a partir da raiz do projeto.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "Betting.h"
#include "Interventions.h"
#include "MapCatalog.h"
#include "Race.h"
#include "Roster.h"
#include "SeedFinder.h"
#include "TestCheck.h"

namespace {

constexpr int SAMPLES = 60;             // corridas simuladas por mapa
constexpr float SIMULATION_LIMIT = 1800.0f;
constexpr float SPEED_SPREAD = 0.15f;   // padrão de PlanOptions
constexpr float MIN_IN_WINDOW = 0.05f;  // fração mínima de corridas dentro da faixa do mapa
// A mediana separa as categorias: simples terminam rápido, difíceis demoram.
constexpr float SIMPLE_MAX_MEDIAN = 30.0f;
constexpr float HARD_MIN_MEDIAN = 90.0f;

bool OverlapsSolid(const TileMap& map, const Rect& rect)
{
    const int x0 = static_cast<int>(std::floor(rect.Min().x / map.tileSize));
    const int x1 = static_cast<int>(std::ceil(rect.Max().x / map.tileSize)) - 1;
    const int y0 = static_cast<int>(std::floor(rect.Min().y / map.tileSize));
    const int y1 = static_cast<int>(std::ceil(rect.Max().y / map.tileSize)) - 1;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (map.IsSolid(x, y, false)) return true;
    return false;
}

// Estrutura do mapa: cabeçalho completo, caminho livre e spawn para o pior caso
// aceito pelo jogo (8 ratos, todos na velocidade máxima sorteável).
void CheckStructure(const MapEntry& entry, const TileMap& map)
{
    CHECK(!map.name.empty());
    CHECK(map.difficulty != MapDifficulty::Unspecified);
    CHECK(map.hasDuration);

    const std::string reach = CheckReachable(map, RaceConfig{}.ratSize);
    if (!reach.empty()) std::fprintf(stderr, "%s: %s\n", entry.path.c_str(), reach.c_str());
    CHECK(reach.empty());

    RaceConfig worst;
    worst.ratCount = MAX_RATS;
    worst.speedFactors.assign(MAX_RATS, 1.0f + SPEED_SPREAD);
    const std::string invalid = worst.Validate(map);
    if (!invalid.empty()) std::fprintf(stderr, "%s: %s\n", entry.path.c_str(), invalid.c_str());
    CHECK(invalid.empty());
}

// Temporada: elencos nos extremos de tamanho, já com engordar/encolher, sempre
// cabem no mapa depois do ajuste (FitSizesToMap) e alcançam o objetivo.
void CheckSeasonSizes(const MapEntry& entry, const TileMap& map)
{
    for (int count : {6, MAX_RATS}) {
        for (float size : {ROSTER_SIZE_MAX * FATTEN_SIZE, ROSTER_SIZE_MIN * SHRINK_SIZE}) {
            std::vector<RosterRat> roster = GenerateRoster(count, 1u);
            for (RosterRat& r : roster) {
                r.size = size;
                r.speedMod = 1.4f; // treino e anabolizante
            }
            RaceConfig cfg = RosterConfig(RaceConfig{}, roster, map);
            const std::string invalid = cfg.Validate(map);
            if (!invalid.empty())
                std::fprintf(stderr, "%s: %d ratos tamanho %.2f: %s\n", entry.path.c_str(), count,
                             static_cast<double>(size), invalid.c_str());
            CHECK(invalid.empty());
            for (int i = 0; i < count; ++i) CHECK(CheckReachable(map, cfg.RatSize(i)).empty());
        }
    }
}

// Física: com 8 ratos, ninguém entra em parede e a velocidade se mantém.
void CheckPhysics(const TileMap& map)
{
    RaceConfig c;
    c.countdown = 0.0f;
    c.ratCount = MAX_RATS;
    c.seed = 7u;
    Race race(c, map);
    bool wallOk = true, speedOk = true;
    for (int i = 0; i < 240 * 60 && race.GetPhase() == RacePhase::Running; ++i) {
        race.Step(c.fixedTimeStep);
        if (race.GetPhase() != RacePhase::Running) break; // ao vencer, os ratos param
        for (const Rat& r : race.GetRats()) {
            wallOk &= !OverlapsSolid(map, race.GetRatRect(r));
            speedOk &= std::fabs(glm::length(r.velocity) - r.speed) < 1e-2f;
        }
    }
    CHECK(wallOk);
    CHECK(speedOk);
}

// Duração: as corridas terminam, a faixa do cabeçalho aceita amostras suficientes
// para o planejador e a mediana bate com a categoria declarada.
void CheckDurations(const MapEntry& entry, const TileMap& map)
{
    std::vector<float> durations;
    int unfinished = 0, inWindow = 0;
    for (int s = 0; s < SAMPLES; ++s) {
        std::mt19937 rng(static_cast<std::uint32_t>(1000 + s));
        RaceConfig c;
        c.countdown = 0.0f;
        c.speedFactors = RollSpeedFactors(c.ratCount, SPEED_SPREAD, rng);
        SimulationResult r = SimulateRace(c, map, static_cast<std::uint32_t>(rng()), SIMULATION_LIMIT);
        if (!r.finished) {
            ++unfinished;
            continue;
        }
        durations.push_back(r.duration);
        inWindow += map.duration.Contains(r.duration) ? 1 : 0;
    }
    CHECK(unfinished == 0);
    if (durations.empty()) return;

    std::sort(durations.begin(), durations.end());
    const float median = durations[durations.size() / 2];
    const float fraction = static_cast<float>(inWindow) / static_cast<float>(SAMPLES);
    std::printf("  %-22s %-8s mediana %6.1f s  faixa %5.1f-%-5.1f aceita %5.1f%%\n", entry.path.c_str(),
                DifficultyName(map.difficulty), median, map.duration.min, map.duration.max, 100.0f * fraction);

    CHECK(fraction >= MIN_IN_WINDOW);
    if (map.difficulty == MapDifficulty::Simple) CHECK(median <= SIMPLE_MAX_MEDIAN);
    if (map.difficulty == MapDifficulty::Hard) CHECK(median >= HARD_MIN_MEDIAN);
}

void TestShippedMaps()
{
    std::vector<std::string> errors;
    std::vector<MapEntry> maps = ListMaps("maps", &errors);
    for (const std::string& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
    CHECK(errors.empty());

    int simple = 0, hard = 0;
    for (const MapEntry& entry : maps) {
        TileMap map;
        std::string error;
        const bool loaded = LoadTileMap(entry.path, map, error);
        CHECK(loaded);
        if (!loaded) continue;
        CHECK(map.name == entry.name && map.difficulty == entry.difficulty);
        simple += map.difficulty == MapDifficulty::Simple;
        hard += map.difficulty == MapDifficulty::Hard;

        const int before = testcheck::failures;
        CheckStructure(entry, map);
        if (testcheck::failures != before) continue; // não simula mapa inválido
        CheckSeasonSizes(entry, map);
        CheckPhysics(map);
        CheckDurations(entry, map);
        if (testcheck::failures != before) std::fprintf(stderr, "  ^ falhas em %s\n", entry.path.c_str());
    }

    // Os três mapas originais têm categoria fixa
    auto difficultyOf = [&](const char* path) {
        int i = FindMap(maps, path);
        return i < 0 ? MapDifficulty::Unspecified : maps[static_cast<std::size_t>(i)].difficulty;
    };
    CHECK(difficultyOf("maps/map1.txt") == MapDifficulty::Hard);
    CHECK(difficultyOf("maps/dvd.txt") == MapDifficulty::Simple);
    CHECK(difficultyOf("maps/template.txt") == MapDifficulty::Simple);
    CHECK(simple >= 5 && hard >= 5);
    std::printf("  %zu mapas: %d simples, %d dificeis\n", maps.size(), simple, hard);
}

} // namespace

int main()
{
    TestShippedMaps();
    return TestSummary("MapsTest");
}
