// Testes do elenco da temporada (atributos e conversão para a física).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "Roster.h"
#include "TestCheck.h"

namespace {

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

TileMap MustParse(const std::string& text)
{
    TileMap map;
    std::string error;
    if (!ParseTileMap(text, map, error)) std::fprintf(stderr, "parse falhou: %s\n", error.c_str());
    return map;
}

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

void TestGenerate()
{
    for (std::uint32_t seed : {1u, 2u, 99u, 123456u}) {
        const auto roster = GenerateRoster(6, seed);
        CHECK(roster.size() == 6);
        std::set<int> colors;
        float lo = 10.0f, hi = 0.0f;
        for (const RosterRat& r : roster) {
            colors.insert(r.color);
            CHECK(r.speed >= ROSTER_SPEED_MIN && r.speed <= ROSTER_SPEED_MAX);
            CHECK(r.size >= ROSTER_SIZE_MIN && r.size <= ROSTER_SIZE_MAX);
            CHECK(r.clumsy >= CLUMSY_MIN && r.clumsy <= CLUMSY_MAX);
            CHECK(r.nose >= 0 && r.nose <= NOSE_MAX);
            CHECK(r.speedMod == 1.0f && r.wins == 0 && r.races == 0 && !r.sponsored);
            lo = std::min(lo, r.speed);
            hi = std::max(hi, r.speed);
        }
        CHECK(colors.size() == 6);
        // Estratificado: sempre há um rato claramente rápido e um claramente lento
        CHECK(lo < ROSTER_SPEED_MIN + (ROSTER_SPEED_MAX - ROSTER_SPEED_MIN) / 6.0f + 1e-4f);
        CHECK(hi > ROSTER_SPEED_MAX - (ROSTER_SPEED_MAX - ROSTER_SPEED_MIN) / 6.0f - 1e-4f);
    }
    // Determinístico e sensível à seed
    const auto a = GenerateRoster(6, 7u), b = GenerateRoster(6, 7u), c = GenerateRoster(6, 8u);
    bool same = true, differs = false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        same &= a[i].speed == b[i].speed && a[i].size == b[i].size && a[i].clumsy == b[i].clumsy && a[i].nose == b[i].nose;
        differs |= a[i].speed != c[i].speed;
    }
    CHECK(same && differs);
    // Quantidade limitada a [1, MAX_RATS]
    CHECK(GenerateRoster(0, 1u).size() == 1);
    CHECK(GenerateRoster(50, 1u).size() == static_cast<std::size_t>(MAX_RATS));

    // Faro é raro: em muitas temporadas, a maioria dos ratos tem FAR baixo
    int low = 0, total = 0;
    for (std::uint32_t seed = 1; seed <= 200; ++seed)
        for (const RosterRat& r : GenerateRoster(6, seed)) {
            ++total;
            low += r.nose <= 3 ? 1 : 0;
        }
    CHECK(low * 2 > total);
}

void TestMappings()
{
    CHECK(Near(ClumsyNoiseDeg(1), 1.0f) && Near(ClumsyNoiseDeg(10), 15.0f));
    CHECK(Near(ClumsyNoiseDeg(-5), 1.0f) && Near(ClumsyNoiseDeg(99), 15.0f));
    CHECK(ClumsyNoiseDeg(4) < ClumsyNoiseDeg(5));
    CHECK(Near(NoseHomingDeg(0), 0.0f) && Near(NoseHomingDeg(10), NOSE_MAX_DEG) && Near(NoseHomingDeg(20), NOSE_MAX_DEG));
    CHECK(std::string(SpeedLabel(0.85f)) == "LENTO" && std::string(SpeedLabel(1.0f)) == "MEDIO" &&
          std::string(SpeedLabel(1.15f)) == "RAPIDO");
    CHECK(std::string(SizeLabel(0.8f)) == "P" && std::string(SizeLabel(1.0f)) == "M" && std::string(SizeLabel(1.2f)) == "G");
    RosterRat r;
    r.speed = 1.1f;
    r.speedMod = 0.9f;
    CHECK(Near(r.EffectiveSpeed(), 0.99f));
}

void TestMaxSizeFactor()
{
    // Corredor de 2 tiles (32): rato de 24 passa até o fator 32/24
    TileMap corridor = MustParse(
        "tile: 16\n---\n"
        "############\n"
        "#SS......GG#\n"
        "#SS......GG#\n"
        "############\n");
    CHECK(Near(MaxSizeFactor(corridor, 24.0f, 2.0f), 32.0f / 24.0f));
    CHECK(Near(MaxSizeFactor(corridor, 24.0f, 1.2f), 1.2f));
    CHECK(MaxSizeFactor(corridor, 40.0f, 2.0f) == 0.0f); // nem o base passa
    CHECK(MaxSizeFactor(corridor, -1.0f, 2.0f) == 0.0f);

    TileMap dvd = MustLoad("maps/dvd.txt");
    CHECK(MaxSizeFactor(dvd, 24.0f, 1.6f) >= 1.0f);
}

void TestRosterConfig()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base;
    auto roster = GenerateRoster(6, 3u);
    roster[2].speedMod = 0.9f;
    roster[4].nose = 10;
    roster[5].clumsy = 10;
    RaceConfig cfg = RosterConfig(base, roster, map);
    CHECK(cfg.Validate(map).empty());
    CHECK(cfg.ratCount == 6 && cfg.speedFactors.size() == 6 && cfg.traits.size() == 6 && cfg.traps.empty());
    CHECK(Near(cfg.speedFactors[2], roster[2].speed * 0.9f));
    CHECK(Near(cfg.traits[4].homingDeg, NOSE_MAX_DEG));
    CHECK(Near(cfg.traits[5].noiseDeg, 15.0f));
    for (std::size_t i = 0; i < 6; ++i) CHECK(Near(cfg.traits[i].sizeFactor, roster[i].size));

    // Mapa apertado: tamanhos grandes são limitados e a configuração fica válida
    TileMap corridor = MustParse(
        "tile: 16\n---\n"
        "##############\n"
        "#SSSSSS....GG#\n"
        "#SSSSSS....GG#\n"
        "##############\n");
    std::vector<RosterRat> big = GenerateRoster(2, 1u);
    big[0].size = 1.25f;
    big[1].size = 1.25f;
    RaceConfig small = base;
    small.ratCount = 2;
    RaceConfig fitted = RosterConfig(small, big, corridor);
    CHECK(fitted.Validate(corridor).empty());
    for (const RatTraits& t : fitted.traits) CHECK(t.sizeFactor <= 32.0f / 24.0f + 1e-4f);

    // FitSizesToMap encolhe quem não cabe no spawn
    RaceConfig crowded = base;
    crowded.ratCount = 3;
    crowded.traits.assign(3, RatTraits{});
    for (RatTraits& t : crowded.traits) t.sizeFactor = 1.9f;
    TileMap tight = MustParse(
        "tile: 16\n---\n"
        "############\n"
        "#SSSSSS...G#\n"
        "#SSSSSS...G#\n"
        "#..........#\n"
        "############\n");
    CHECK(!crowded.Validate(tight).empty());
    CHECK(FitSizesToMap(crowded, tight).empty());
    CHECK(crowded.Validate(tight).empty());
    for (const RatTraits& t : crowded.traits) CHECK(t.sizeFactor <= 1.9f);
}

} // namespace

int main()
{
    TestGenerate();
    TestMappings();
    TestMaxSizeFactor();
    TestRosterConfig();
    return TestSummary("RosterTest");
}
