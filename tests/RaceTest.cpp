// Testes da simulação da corrida (não precisam de contexto OpenGL).
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Race.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++checks;                                                                   \
        if (!(cond)) {                                                              \
            ++failures;                                                             \
            std::fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                           \
    } while (0)

constexpr float PI = 3.14159265358979323846f;

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }
bool Near(const glm::vec2& a, const glm::vec2& b, float eps = 1e-3f) { return Near(a.x, b.x, eps) && Near(a.y, b.y, eps); }

// Menor ângulo (graus) entre a direção do vetor e qualquer eixo.
float AxisAngleDeg(const glm::vec2& v)
{
    float a = std::atan2(std::fabs(v.y), std::fabs(v.x)) * 180.0f / PI; // [0, 90]
    return std::fmin(a, 90.0f - a);
}

TileMap MustParse(const std::string& text)
{
    TileMap map;
    std::string error;
    if (!ParseTileMap(text, map, error)) std::fprintf(stderr, "parse falhou: %s\n", error.c_str());
    return map;
}

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

// Arena aberta 20x10 tiles de 16 (320 x 160), spawn 3x8 à esquerda, objetivo à direita.
TileMap OpenArena()
{
    return MustParse(
        "tile: 16\n---\n"
        "....................\n"
        ".SSS................\n"
        ".SSS................\n"
        ".SSS................\n"
        ".SSS.............GG.\n"
        ".SSS.............GG.\n"
        ".SSS................\n"
        ".SSS................\n"
        ".SSS................\n"
        "....................\n");
}

RaceConfig NoNoiseConfig()
{
    RaceConfig c;
    c.countdown = 0.0f;
    c.collisionNoiseDeg = 0.0f;
    c.minAxisAngleDeg = 0.0f;
    return c;
}

// Roda a corrida até terminar ou até `limit` segundos simulados.
void RunToEnd(Race& race, float limit)
{
    const float dt = race.GetConfig().fixedTimeStep;
    for (float t = 0.0f; t < limit && race.GetPhase() == RacePhase::Running; t += dt) race.Step(dt);
}

// Algum tile sólido sobreposto (estritamente) ao retângulo?
bool OverlapsSolid(const TileMap& map, const Rect& r, bool gateClosed)
{
    int x0 = static_cast<int>(std::floor(r.Min().x / map.tileSize));
    int x1 = static_cast<int>(std::ceil(r.Max().x / map.tileSize)) - 1;
    int y0 = static_cast<int>(std::floor(r.Min().y / map.tileSize));
    int y1 = static_cast<int>(std::ceil(r.Max().y / map.tileSize)) - 1;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (map.IsSolid(x, y, gateClosed) && OverlapArea(r, map.TileRect(x, y)) > 1e-3f) return true;
    return false;
}

// Invariantes em todos os passos: velocidade constante, nunca dentro de parede,
// direção longe dos eixos.
void CheckInvariantsDuringRace(const TileMap& map, std::uint32_t seed, int ratCount)
{
    RaceConfig c;
    c.countdown = 0.0f;
    c.ratCount = ratCount;
    c.seed = seed;
    Race race(c, map);
    bool speedOk = true, wallOk = true, axisOk = true;
    for (int i = 0; i < 240 * 90 && race.GetPhase() == RacePhase::Running; ++i) {
        race.Step(c.fixedTimeStep);
        if (race.GetPhase() != RacePhase::Running) break;
        for (const Rat& r : race.GetRats()) {
            speedOk &= Near(glm::length(r.velocity), c.speed, 1e-2f);
            wallOk &= !OverlapsSolid(map, race.GetRatRect(r), false);
            axisOk &= AxisAngleDeg(r.velocity) >= c.minAxisAngleDeg - 1e-2f;
        }
    }
    CHECK(speedOk);
    CHECK(wallOk);
    CHECK(axisOk);
}

void TestValidate()
{
    TileMap map = OpenArena();
    RaceConfig c;
    CHECK(c.Validate(map).empty());

    const float nan = std::numeric_limits<float>::quiet_NaN();
    RaceConfig bad = c; bad.ratCount = 0;          CHECK(!bad.Validate(map).empty());
    bad = c; bad.ratCount = 9;                     CHECK(!bad.Validate(map).empty());
    bad = c; bad.speed = 0.0f;                     CHECK(!bad.Validate(map).empty());
    bad = c; bad.speed = nan;                      CHECK(!bad.Validate(map).empty());
    bad = c; bad.speed = 1e6f;                     CHECK(!bad.Validate(map).empty()); // atravessaria paredes
    bad = c; bad.ratSize = -1.0f;                  CHECK(!bad.Validate(map).empty());
    bad = c; bad.countdown = -1.0f;                CHECK(!bad.Validate(map).empty());
    bad = c; bad.minAxisAngleDeg = 45.0f;          CHECK(!bad.Validate(map).empty());
    bad = c; bad.collisionNoiseDeg = -1.0f;        CHECK(!bad.Validate(map).empty());

    // Spawn de 3x8 tiles: Validate tem que concordar com PickSpawnPositions.
    int capacity = static_cast<int>(
        Race::PickSpawnPositions(map, c.ratSize, map.CellsOfType(Tile::Spawn), 99).size());
    CHECK(capacity >= 4);
    bad = c; bad.ratCount = capacity;              CHECK(bad.ratCount > 8 || bad.Validate(map).empty());
    if (capacity < 8) {
        bad = c; bad.ratCount = capacity + 1;
        CHECK(bad.Validate(map).find("spawn") != std::string::npos);
    }

    // Spawn que não comporta nem um rato
    TileMap tiny = MustParse("tile: 16\n---\n###\n#S#\n###\n...G\n");
    bad = c; bad.ratCount = 1;
    CHECK(bad.Validate(tiny).find("spawn") != std::string::npos);
}

void TestNormalizeDirection()
{
    const float minAxis = 10.0f * PI / 180.0f;
    glm::vec2 v = physics::NormalizeDirection({3.0f, 4.0f}, 10.0f, minAxis);
    CHECK(Near(v, {6.0f, 8.0f}));
    v = physics::NormalizeDirection({-3.0f, -4.0f}, 10.0f, minAxis);
    CHECK(Near(v, {-6.0f, -8.0f}));

    const glm::vec2 inputs[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 0.01f}, {-0.01f, 1}, {-1, -0.001f}, {0.02f, -1}};
    for (const glm::vec2& in : inputs) {
        glm::vec2 out = physics::NormalizeDirection(in, 5.0f, minAxis);
        CHECK(Near(glm::length(out), 5.0f));
        CHECK(AxisAngleDeg(out) >= 10.0f - 1e-3f);
        if (std::fabs(in.x) > std::fabs(in.y)) CHECK(out.x * in.x > 0.0f);
        else CHECK(out.y * in.y > 0.0f);
    }

    v = physics::NormalizeDirection({0, 0}, 2.0f, minAxis);
    CHECK(Near(glm::length(v), 2.0f));
    CHECK(Near(AxisAngleDeg(v), 45.0f));

    CHECK(Near(physics::Rotate({1, 0}, PI * 0.5f), {0, 1}));
    CHECK(Near(physics::Rotate({1, 1}, PI), {-1, -1}));
}

void TestResolveTiles()
{
    // Parede na coluna 5 (x em [80, 96)), portão na coluna 2 (x em [32, 48))
    TileMap map = MustParse(
        "tile: 16\n---\n"
        "..=..#....\n"
        "..=..#....\n"
        "S.=..#...G\n"
        "..=..#....\n");
    const float h = 10.0f;
    Rat r;

    // Entrou na parede indo para +X: encaixa à esquerda dela e inverte vx
    r.position = {72.0f, 24.0f}; r.velocity = {3.0f, 4.0f};
    CHECK(physics::ResolveTiles(r, h, map, false, 0));
    CHECK(Near(r.position.x, 70.0f));
    CHECK(Near(r.velocity, {-3.0f, 4.0f}));

    // Mesma parede vinda da direita
    r.position = {104.0f, 24.0f}; r.velocity = {-3.0f, 4.0f};
    CHECK(physics::ResolveTiles(r, h, map, false, 0));
    CHECK(Near(r.position.x, 106.0f));
    CHECK(Near(r.velocity, {3.0f, 4.0f}));

    // Empurrado contra a parede andando para longe dela: corrige sem rebater
    r.position = {72.0f, 24.0f}; r.velocity = {-3.0f, 4.0f};
    CHECK(!physics::ResolveTiles(r, h, map, false, 0));
    CHECK(Near(r.position.x, 70.0f));
    CHECK(Near(r.velocity, {-3.0f, 4.0f}));

    // Borda da grade (fora = parede): topo em y = 64
    r.position = {120.0f, 58.0f}; r.velocity = {3.0f, 4.0f};
    CHECK(physics::ResolveTiles(r, h, map, false, 1));
    CHECK(Near(r.position.y, 54.0f));
    CHECK(Near(r.velocity, {3.0f, -4.0f}));

    // Portão: sólido fechado, livre aberto
    r.position = {28.0f, 24.0f}; r.velocity = {3.0f, 4.0f};
    CHECK(!physics::ResolveTiles(r, h, map, false, 0));
    CHECK(Near(r.position.x, 28.0f));
    CHECK(physics::ResolveTiles(r, h, map, true, 0));
    CHECK(Near(r.position.x, 22.0f));

    // Encostar exatamente na face não é colisão
    r.position = {70.0f, 24.0f}; r.velocity = {3.0f, 4.0f};
    CHECK(!physics::ResolveTiles(r, h, map, false, 0));
    CHECK(Near(r.position.x, 70.0f));
}

void TestPairCollision()
{
    bool bounced = false;
    Rat a, b;
    a.position = {0.0f, 0.0f};  a.velocity = {3.0f, 4.0f};
    b.position = {9.0f, 1.0f};  b.velocity = {-3.0f, 4.0f};
    CHECK(physics::ResolvePair(a, b, 5.0f, bounced) == 0);
    CHECK(bounced);
    CHECK(Near(a.velocity, {-3.0f, 4.0f}));
    CHECK(Near(b.velocity, {3.0f, 4.0f}));
    CHECK(Near(b.position.x - a.position.x, 10.0f));

    a.position = {0.0f, 0.0f};  a.velocity = {3.0f, 4.0f};
    b.position = {2.0f, 9.5f};  b.velocity = {3.0f, -4.0f};
    CHECK(physics::ResolvePair(a, b, 5.0f, bounced) == 1);
    CHECK(bounced);
    CHECK(Near(a.velocity, {3.0f, -4.0f}));
    CHECK(Near(b.position.y - a.position.y, 10.0f));

    // Sobrepostos mas se afastando: separa sem trocar
    a.position = {0.0f, 0.0f};  a.velocity = {-3.0f, 4.0f};
    b.position = {9.0f, 0.0f};  b.velocity = {3.0f, 4.0f};
    CHECK(physics::ResolvePair(a, b, 5.0f, bounced) == 0);
    CHECK(!bounced);
    CHECK(Near(a.velocity, {-3.0f, 4.0f}));
    CHECK(Near(b.position.x - a.position.x, 10.0f));

    // Só encostando
    a.position = {0.0f, 0.0f};
    b.position = {10.0f, 0.0f};
    CHECK(physics::ResolvePair(a, b, 5.0f, bounced) == -1);
    CHECK(!bounced);

    // Momento conservado na troca
    a.position = {0.0f, 0.0f};  a.velocity = {4.0f, 3.0f};
    b.position = {8.0f, -2.0f}; b.velocity = {-1.0f, 2.0f};
    glm::vec2 before = a.velocity + b.velocity;
    physics::ResolvePair(a, b, 5.0f, bounced);
    CHECK(Near(a.velocity + b.velocity, before));
}

void TestSpawn()
{
    TileMap map = MustLoad("maps/map1.txt");
    for (std::uint32_t seed : {1u, 2u, 3u, 77u}) {
        RaceConfig c;
        c.ratCount = 8;
        c.seed = seed;
        CHECK(c.Validate(map).empty());
        Race race(c, map);
        CHECK(race.GetPhase() == RacePhase::Countdown);
        const auto& rats = race.GetRats();
        CHECK(rats.size() == 8);
        for (std::size_t i = 0; i < rats.size(); ++i) {
            CHECK(map.At(map.CellAt(rats[i].position).x, map.CellAt(rats[i].position).y) == Tile::Spawn);
            CHECK(!OverlapsSolid(map, race.GetRatRect(rats[i]), true));
            CHECK(race.GoalOverlap(rats[i]) == 0.0f);
            CHECK(Near(glm::length(rats[i].velocity), c.speed, 1e-2f));
            CHECK(AxisAngleDeg(rats[i].velocity) >= c.minAxisAngleDeg - 1e-2f);
            for (std::size_t j = i + 1; j < rats.size(); ++j) {
                CHECK(!Overlaps(race.GetRatRect(rats[i]), race.GetRatRect(rats[j])));
                CHECK(rats[i].colorName != rats[j].colorName);
            }
        }
    }

    // Sementes diferentes variam a largada
    RaceConfig c;
    c.seed = 1;
    Race a(c, map);
    c.seed = 2;
    Race b(c, map);
    bool differs = false;
    for (std::size_t i = 0; i < a.GetRats().size(); ++i)
        differs |= !Near(a.GetRats()[i].position, b.GetRats()[i].position);
    CHECK(differs);
}

void TestCountdownAndGate()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    c.countdown = 1.0f;
    Race race(c, map);
    CHECK(race.IsGateClosed());
    std::vector<glm::vec2> start;
    for (const Rat& r : race.GetRats()) start.push_back(r.position);

    for (int i = 0; i < 4; ++i) race.Update(0.2f);
    CHECK(race.GetPhase() == RacePhase::Countdown);
    CHECK(Near(race.GetCountdownRemaining(), 0.2f));
    for (std::size_t i = 0; i < start.size(); ++i) CHECK(Near(race.GetRats()[i].position, start[i]));

    race.Update(0.25f);
    CHECK(race.GetPhase() == RacePhase::Running);
    CHECK(!race.IsGateClosed());
    CHECK(Near(race.GetElapsed(), 0.05f, c.fixedTimeStep + 1e-4f));
    bool moved = false;
    for (std::size_t i = 0; i < start.size(); ++i) moved |= !Near(race.GetRats()[i].position, start[i]);
    CHECK(moved);

    float before = race.GetElapsed();
    race.Update(-1.0f);
    race.Update(std::numeric_limits<float>::quiet_NaN());
    CHECK(Near(race.GetElapsed(), before));

    Race other(c, map);
    other.StartNow();
    CHECK(other.GetPhase() == RacePhase::Running);

    // Com o portão aberto um rato atravessa a coluna do portão
    TileMap gated = MustParse(
        "tile: 16\n---\n"
        "...=......\n"
        "SS.=.....G\n"
        "SS.=......\n"
        "...=......\n");
    RaceConfig nc = NoNoiseConfig();
    nc.ratCount = 1;
    Race g(nc, gated);
    Rat& r = g.GetRats()[0];
    r.position = {40.0f, 32.0f};
    r.velocity = glm::normalize(glm::vec2(1.0f, 0.3f)) * nc.speed;
    for (int i = 0; i < 60; ++i) g.Step(nc.fixedTimeStep);
    CHECK(g.GetRats()[0].position.x > 64.0f + 12.0f); // passou do portão (x = 48..64)
}

void TestDvdReflectionWithoutNoise()
{
    TileMap map = OpenArena();
    RaceConfig c = NoNoiseConfig();
    c.ratCount = 1;
    Race race(c, map);
    Rat& r = race.GetRats()[0];
    const float W = map.WorldSize().x;
    r.position = {W - 20.0f, 20.0f};
    r.velocity = glm::normalize(glm::vec2(3.0f, 4.0f)) * c.speed;
    glm::vec2 v0 = r.velocity;
    for (int i = 0; i < 30; ++i) race.Step(c.fixedTimeStep);
    CHECK(race.GetPhase() == RacePhase::Running);
    CHECK(Near(race.GetRats()[0].velocity, {-v0.x, v0.y}, 1e-2f));
    CHECK(race.GetBounceCount() == 1);
    CHECK(race.GetRats()[0].position.x <= W - 12.0f + 1e-3f);
}

void TestCornerBounce()
{
    // Indo direto para o canto, inverte os dois eixos e não fica preso
    TileMap map = OpenArena();
    RaceConfig c = NoNoiseConfig();
    c.ratCount = 1;
    Race race(c, map);
    Rat& r = race.GetRats()[0];
    const glm::vec2 world = map.WorldSize();
    r.position = world - glm::vec2(14.0f);
    r.velocity = glm::normalize(glm::vec2(1.0f, 1.0f)) * c.speed;
    for (int i = 0; i < 60; ++i) race.Step(c.fixedTimeStep);
    const Rat& after = race.GetRats()[0];
    CHECK(after.velocity.x < 0.0f && after.velocity.y < 0.0f);
    CHECK(after.position.x < world.x - 20.0f && after.position.y < world.y - 20.0f);
}

void TestWallBlocksPassage()
{
    // Parede de 1 tile entre o rato e o objetivo: ele nunca a atravessa
    TileMap map = MustParse(
        "tile: 16\n---\n"
        "SS..#.....\n"
        "SS..#....G\n"
        "SS..#.....\n"
        "SS..#.....\n");
    RaceConfig c;
    c.countdown = 0.0f;
    c.ratCount = 2;
    Race race(c, map);
    RunToEnd(race, 60.0f);
    CHECK(race.GetPhase() == RacePhase::Running);
    for (const Rat& r : race.GetRats()) CHECK(r.position.x < 64.0f);
}

void TestWinnerAndStop()
{
    TileMap map = OpenArena();
    RaceConfig c = NoNoiseConfig();
    c.ratCount = 2;
    Race race(c, map);
    auto& rats = race.GetRats();
    // Objetivo: colunas 17-18, linhas 4-5 (x em [272, 304), y em [64, 96))
    rats[1].position = {272.0f - 13.0f, 80.0f};
    rats[1].velocity = glm::normalize(glm::vec2(1.0f, 0.05f)) * c.speed;
    rats[0].position = {100.0f, 100.0f};
    rats[0].velocity = glm::normalize(glm::vec2(-1.0f, -1.0f)) * c.speed;

    RunToEnd(race, 1.0f);
    CHECK(race.GetPhase() == RacePhase::Finished);
    CHECK(race.GetWinner() == 1);
    for (const Rat& r : race.GetRats()) CHECK(Near(r.velocity, {0.0f, 0.0f}));

    glm::vec2 frozen = race.GetRats()[0].position;
    race.Step(c.fixedTimeStep);
    race.Update(1.0f);
    CHECK(Near(race.GetRats()[0].position, frozen));
    CHECK(race.GetWinner() == 1);
}

void TestSimultaneousArrivalPicksDeeperRat()
{
    TileMap map = OpenArena();
    RaceConfig c = NoNoiseConfig();
    c.ratCount = 2;
    Race race(c, map);
    auto& rats = race.GetRats();
    // Objetivo y em [64, 96); rato 0 encosta de cima por 0.1, rato 1 de baixo por 0.5
    rats[0].position = {288.0f, 96.0f + 12.0f - 0.1f};
    rats[1].position = {288.0f, 64.0f - 12.0f + 0.5f};
    rats[0].velocity = {0.0f, 0.0f};
    rats[1].velocity = {0.0f, 0.0f};
    race.Step(c.fixedTimeStep);
    CHECK(race.GetWinner() == 1);
}

void TestDeterminism()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    c.countdown = 0.0f;
    c.seed = 1234;
    Race a(c, map), b(c, map);
    RunToEnd(a, 900.0f);
    RunToEnd(b, 900.0f);
    CHECK(a.GetWinner() == b.GetWinner());
    CHECK(Near(a.GetElapsed(), b.GetElapsed(), 1e-6f));

    a.Reset(1234);
    RunToEnd(a, 900.0f);
    CHECK(a.GetWinner() == b.GetWinner());
    CHECK(Near(a.GetElapsed(), b.GetElapsed(), 1e-6f));
}

void TestRacesFinish(const char* path, int races, float limit)
{
    TileMap map = MustLoad(path);
    int unfinished = 0;
    double total = 0.0;
    float longest = 0.0f;
    std::vector<int> wins(8, 0);
    for (int s = 0; s < races; ++s) {
        RaceConfig c;
        c.countdown = 0.0f;
        c.seed = static_cast<std::uint32_t>(s + 1);
        Race race(c, map);
        RunToEnd(race, limit);
        if (race.GetPhase() != RacePhase::Finished) { ++unfinished; continue; }
        total += race.GetElapsed();
        longest = std::fmax(longest, race.GetElapsed());
        ++wins[race.GetWinner()];
    }
    CHECK(unfinished == 0);
    int finished = races - unfinished;
    std::printf("  %s: %d corridas, %d sem fim; media %.1f s, maior %.1f s; vitorias:", path, races, unfinished,
                finished ? total / finished : 0.0, longest);
    for (int i = 0; i < 6; ++i) std::printf(" %d", wins[i]);
    std::printf("\n");
}

void TestPerRatSpeed()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    c.countdown = 0.0f;
    c.ratCount = 4;
    c.speedFactors = {0.8f, 1.0f, 1.2f, 0.9f};
    CHECK(c.Validate(map).empty());
    CHECK(Near(c.MaxSpeed(), c.speed * 1.2f));
    CHECK(Near(c.SpeedFactor(2), 1.2f) && Near(c.SpeedFactor(99), 1.0f));

    Race race(c, map);
    for (int i = 0; i < 4; ++i) CHECK(Near(race.GetRats()[i].speed, c.speed * c.speedFactors[i]));

    // Cada rato mantém a própria velocidade em todos os passos, mesmo após colisões
    bool speedOk = true, wallOk = true;
    for (int step = 0; step < 240 * 60 && race.GetPhase() == RacePhase::Running; ++step) {
        race.Step(c.fixedTimeStep);
        if (race.GetPhase() != RacePhase::Running) break;
        for (const Rat& r : race.GetRats()) {
            speedOk &= Near(glm::length(r.velocity), r.speed, 1e-2f);
            wallOk &= !OverlapsSolid(map, race.GetRatRect(r), false);
        }
    }
    CHECK(speedOk);
    CHECK(wallOk);
    CHECK(race.GetBounceCount() > 0);

    // Determinismo com fatores
    Race a(c, map), b(c, map);
    RunToEnd(a, 900.0f);
    RunToEnd(b, 900.0f);
    CHECK(a.GetWinner() == b.GetWinner() && a.GetElapsed() == b.GetElapsed());

    // Mais rápido percorre mais distância em linha reta
    TileMap open = OpenArena();
    RaceConfig nc = NoNoiseConfig();
    nc.ratCount = 2;
    nc.speedFactors = {1.25f, 0.75f};
    Race straight(nc, open);
    auto& rats = straight.GetRats();
    rats[0].position = {80.0f, 40.0f};
    rats[1].position = {80.0f, 120.0f};
    rats[0].velocity = glm::normalize(glm::vec2(1.0f, 0.2f)) * rats[0].speed;
    rats[1].velocity = glm::normalize(glm::vec2(1.0f, -0.2f)) * rats[1].speed;
    glm::vec2 p0 = rats[0].position, p1 = rats[1].position;
    for (int i = 0; i < 24; ++i) straight.Step(nc.fixedTimeStep); // 0.1 s, sem colisão
    float d0 = glm::length(straight.GetRats()[0].position - p0);
    float d1 = glm::length(straight.GetRats()[1].position - p1);
    CHECK(Near(d0, nc.speed * 1.25f * 0.1f, 0.05f));
    CHECK(Near(d1, nc.speed * 0.75f * 0.1f, 0.05f));

    // Validate: tamanho errado, fator inválido, passo grande demais pela maior velocidade
    RaceConfig bad = c;
    bad.speedFactors = {1.0f, 1.0f};
    CHECK(!bad.Validate(map).empty());
    bad.speedFactors = {1.0f, 1.0f, 0.0f, 1.0f};
    CHECK(!bad.Validate(map).empty());
    bad.speedFactors = {1.0f, 1.0f, 3.5f, 1.0f};
    CHECK(!bad.Validate(map).empty());
    bad = c;
    bad.speed = 1000.0f;                       // 1000/240 = 4.2 < 12: ok sozinho
    bad.speedFactors = {1.0f, 1.0f, 3.0f, 1.0f}; // 3000/240 = 12.5 >= 12: recusa
    CHECK(!bad.Validate(map).empty());
    bad.speedFactors.clear();
    CHECK(bad.Validate(map).empty());

    // Nomes e cores públicos
    CHECK(std::string(RatColorName(0)) == "Laranja" && std::string(RatColorName(7)) == "Ciano");
    CHECK(std::string(RatColorName(8)) == "?" && std::string(RatColorName(-1)) == "?");
    CHECK(race.GetRats()[1].color == RatColor(1));
}

} // namespace

int main()
{
    TestValidate();
    TestNormalizeDirection();
    TestResolveTiles();
    TestPairCollision();
    TestSpawn();
    TestCountdownAndGate();
    TestDvdReflectionWithoutNoise();
    TestCornerBounce();
    TestWallBlocksPassage();
    TestWinnerAndStop();
    TestSimultaneousArrivalPicksDeeperRat();
    TestDeterminism();
    TestPerRatSpeed();

    TileMap dvd = MustLoad("maps/dvd.txt");
    TileMap map1 = MustLoad("maps/map1.txt");
    for (std::uint32_t seed : {1u, 2u, 3u}) {
        CheckInvariantsDuringRace(dvd, seed, 8);
        CheckInvariantsDuringRace(map1, seed, 8);
    }
    TestRacesFinish("maps/dvd.txt", 200, 1800.0f);
    TestRacesFinish("maps/map1.txt", 100, 1800.0f);

    std::printf("RaceTest: %d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
