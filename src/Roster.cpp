#include "Roster.h"

#include <algorithm>
#include <cmath>
#include <random>

std::vector<RosterRat> GenerateRoster(int count, std::uint32_t seed)
{
    count = std::clamp(count, 1, MAX_RATS);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    // Uma velocidade por faixa de largura igual, com jitter dentro da faixa
    std::vector<float> speeds;
    const float band = (ROSTER_SPEED_MAX - ROSTER_SPEED_MIN) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) speeds.push_back(ROSTER_SPEED_MIN + band * (static_cast<float>(i) + unit(rng)));
    std::shuffle(speeds.begin(), speeds.end(), rng);

    std::uniform_int_distribution<int> clumsyDist(CLUMSY_MIN, CLUMSY_MAX);
    std::vector<RosterRat> roster;
    for (int i = 0; i < count; ++i) {
        RosterRat rat;
        rat.color = i;
        rat.speed = speeds[static_cast<std::size_t>(i)];
        rat.size = ROSTER_SIZE_MIN + (ROSTER_SIZE_MAX - ROSTER_SIZE_MIN) * unit(rng);
        rat.clumsy = clumsyDist(rng);
        const float u = unit(rng);
        rat.nose = std::min(NOSE_MAX, static_cast<int>(std::floor(u * u * static_cast<float>(NOSE_MAX + 1))));
        roster.push_back(rat);
    }
    return roster;
}

float ClumsyNoiseDeg(int clumsy)
{
    clumsy = std::clamp(clumsy, CLUMSY_MIN, CLUMSY_MAX);
    return 1.0f + 14.0f * static_cast<float>(clumsy - CLUMSY_MIN) / static_cast<float>(CLUMSY_MAX - CLUMSY_MIN);
}

float NoseHomingDeg(int nose)
{
    return NOSE_MAX_DEG * static_cast<float>(std::clamp(nose, 0, NOSE_MAX)) / static_cast<float>(NOSE_MAX);
}

const char* SpeedLabel(float speed)
{
    if (speed < 0.94f) return "LENTO";
    if (speed > 1.06f) return "RAPIDO";
    return "MEDIO";
}

const char* SizeLabel(float size)
{
    if (size < 0.92f) return "P";
    if (size > 1.08f) return "G";
    return "M";
}

float MaxSizeFactor(const TileMap& map, float ratSize, float upper)
{
    if (!std::isfinite(ratSize) || ratSize <= 0.0f || map.tileSize <= 0.0f) return 0.0f;
    if (!CheckReachable(map, ratSize).empty()) return 0.0f;
    upper = std::max(1.0f, upper);
    if (CheckReachable(map, ratSize * upper).empty()) return upper;
    // CheckReachable só muda quando a aresta passa um múltiplo do tile: o maior
    // bloco de k tiles que ainda alcança define o limite.
    const int kBase = std::max(1, static_cast<int>(std::ceil(ratSize / map.tileSize - 1e-4f)));
    float best = 1.0f;
    for (int k = kBase; static_cast<float>(k) * map.tileSize < ratSize * upper; ++k) {
        const float edge = static_cast<float>(k) * map.tileSize;
        if (!CheckReachable(map, edge).empty()) break;
        best = std::max(best, edge / ratSize);
    }
    return std::min(best, upper);
}

std::string FitSizesToMap(RaceConfig& cfg, const TileMap& map)
{
    if (cfg.traits.empty()) return cfg.Validate(map);
    const float cap = MaxSizeFactor(map, cfg.ratSize, 2.0f);
    for (RatTraits& t : cfg.traits) {
        if (cap > 0.0f) t.sizeFactor = std::min(t.sizeFactor, cap);
    }
    std::string error = cfg.Validate(map);
    // Spawn apertado: aproxima de 1 os maiores que 1, em 4 passos
    for (int step = 0; step < 4 && !error.empty(); ++step) {
        for (RatTraits& t : cfg.traits)
            if (t.sizeFactor > 1.0f) t.sizeFactor = 1.0f + (t.sizeFactor - 1.0f) * 0.5f;
        if (step == 3)
            for (RatTraits& t : cfg.traits) t.sizeFactor = std::min(t.sizeFactor, 1.0f);
        error = cfg.Validate(map);
    }
    return error;
}

RaceConfig RosterConfig(const RaceConfig& base, const std::vector<RosterRat>& roster, const TileMap& map)
{
    RaceConfig cfg = base;
    cfg.ratCount = static_cast<int>(roster.size());
    cfg.speedFactors.clear();
    cfg.traits.clear();
    cfg.traps.clear();
    for (const RosterRat& rat : roster) {
        cfg.speedFactors.push_back(std::clamp(rat.EffectiveSpeed(), 0.3f, 3.0f));
        RatTraits t;
        t.sizeFactor = std::clamp(rat.size, 0.3f, 2.0f);
        t.noiseDeg = ClumsyNoiseDeg(rat.clumsy);
        t.homingDeg = NoseHomingDeg(rat.nose);
        cfg.traits.push_back(t);
    }
    FitSizesToMap(cfg, map);
    return cfg;
}
