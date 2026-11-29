#include "Race.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float PI = 3.14159265358979323846f;
constexpr float HALF_PI = PI * 0.5f;
constexpr float MAX_FRAME_TIME = 0.25f; // evita a "espiral da morte" após travamentos

struct RatStyle
{
    const char* name;
    glm::vec3 color;
};

// Amarelo fica de fora: é a cor do objetivo.
const RatStyle RAT_STYLES[] = {
    {"Laranja",  {1.00f, 0.55f, 0.10f}},
    {"Azul",     {0.20f, 0.40f, 1.00f}},
    {"Vermelho", {0.90f, 0.15f, 0.15f}},
    {"Rosa",     {1.00f, 0.50f, 0.75f}},
    {"Cinza",    {0.55f, 0.55f, 0.55f}},
    {"Branco",   {0.95f, 0.95f, 0.95f}},
    {"Marrom",   {0.50f, 0.30f, 0.15f}},
    {"Ciano",    {0.20f, 0.90f, 0.90f}},
};
static_assert(sizeof(RAT_STYLES) / sizeof(RAT_STYLES[0]) == MAX_RATS, "um estilo por rato");

float DegToRad(float deg) { return deg * PI / 180.0f; }

bool IsPositiveFinite(float v) { return std::isfinite(v) && v > 0.0f; }

// Faixa de células [first, last] que um intervalo aberto (lo, hi) do mundo cobre.
void CellRange(float lo, float hi, float tile, int& first, int& last)
{
    first = static_cast<int>(std::floor(lo / tile));
    last = static_cast<int>(std::ceil(hi / tile)) - 1;
}

bool OverlapsTile(const TileMap& map, const Rect& rect, bool gateClosed, Tile goalCheck = Tile::Wall)
{
    int x0, x1, y0, y1;
    CellRange(rect.Min().x, rect.Max().x, map.tileSize, x0, x1);
    CellRange(rect.Min().y, rect.Max().y, map.tileSize, y0, y1);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (map.IsSolid(x, y, gateClosed)) return true;
            if (goalCheck == Tile::Goal && map.At(x, y) == Tile::Goal) return true;
        }
    }
    return false;
}

} // namespace

const char* RatColorName(int index)
{
    return (index >= 0 && index < MAX_RATS) ? RAT_STYLES[index].name : "?";
}

glm::vec3 RatColor(int index)
{
    return (index >= 0 && index < MAX_RATS) ? RAT_STYLES[index].color : glm::vec3(1.0f);
}

float RaceConfig::SpeedFactor(int rat) const
{
    if (speedFactors.empty() || rat < 0 || rat >= static_cast<int>(speedFactors.size())) return 1.0f;
    return speedFactors[static_cast<std::size_t>(rat)];
}

float RaceConfig::MaxSpeed() const
{
    float factor = 1.0f;
    if (!speedFactors.empty()) factor = *std::max_element(speedFactors.begin(), speedFactors.end());
    return speed * factor;
}

std::string RaceConfig::Validate(const TileMap& map) const
{
    if (!IsPositiveFinite(ratSize)) return "tamanho do rato invalido";
    if (!IsPositiveFinite(speed)) return "velocidade invalida";
    if (!IsPositiveFinite(fixedTimeStep)) return "passo de tempo invalido";
    if (!IsPositiveFinite(map.tileSize) || map.width <= 0 || map.height <= 0) return "mapa invalido";
    if (!std::isfinite(countdown) || countdown < 0.0f) return "contagem regressiva invalida";
    if (!std::isfinite(collisionNoiseDeg) || collisionNoiseDeg < 0.0f || collisionNoiseDeg > 45.0f)
        return "ruido de colisao deve estar em [0, 45] graus";
    if (!std::isfinite(minAxisAngleDeg) || minAxisAngleDeg < 0.0f || minAxisAngleDeg >= 45.0f)
        return "angulo minimo em relacao aos eixos deve estar em [0, 45) graus";
    if (ratCount < 1 || ratCount > MAX_RATS) return "quantidade de ratos deve estar entre 1 e 8";
    if (!speedFactors.empty()) {
        if (static_cast<int>(speedFactors.size()) != ratCount)
            return "speedFactors precisa ter um valor por rato";
        for (float f : speedFactors)
            if (!IsPositiveFinite(f) || f > 3.0f) return "fator de velocidade deve estar em (0, 3]";
    }

    // O deslocamento por passo precisa ser pequeno o bastante para não atravessar
    // outro rato nem ser empurrado para o lado errado de uma parede.
    const float stepDistance = MaxSpeed() * fixedTimeStep;
    if (stepDistance >= ratSize * 0.5f || stepDistance >= (ratSize + map.tileSize) * 0.5f)
        return "velocidade alta demais para o passo de tempo";

    // Mesmo critério de Reset: a ordem natural das células precisa comportar todos
    const auto positions = Race::PickSpawnPositions(map, ratSize, map.CellsOfType(Tile::Spawn), ratCount);
    if (static_cast<int>(positions.size()) < ratCount) {
        return "o spawn do mapa comporta so " + std::to_string(positions.size()) + " rato(s), pedidos " +
               std::to_string(ratCount);
    }
    return "";
}

namespace physics {

glm::vec2 Rotate(const glm::vec2& v, float radians)
{
    float c = std::cos(radians), s = std::sin(radians);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

glm::vec2 NormalizeDirection(const glm::vec2& velocity, float speed, float minAxisRad)
{
    float angle = (glm::length(velocity) > 1e-6f) ? std::atan2(velocity.y, velocity.x) : HALF_PI * 0.5f;
    if (angle < 0.0f) angle += 2.0f * PI;

    float quadrant = std::floor(angle / HALF_PI);
    if (quadrant > 3.0f) quadrant = 3.0f; // angle == 2*PI por arredondamento
    float local = angle - quadrant * HALF_PI;
    local = std::clamp(local, minAxisRad, HALF_PI - minAxisRad);

    float finalAngle = quadrant * HALF_PI + local;
    return {std::cos(finalAngle) * speed, std::sin(finalAngle) * speed};
}

bool ResolveTiles(Rat& rat, float halfSize, const TileMap& map, bool gateClosed, int axis)
{
    const int other = 1 - axis;
    const float t = map.tileSize;

    int a0, a1, o0, o1;
    CellRange(rat.position[axis] - halfSize, rat.position[axis] + halfSize, t, a0, a1);
    CellRange(rat.position[other] - halfSize, rat.position[other] + halfSize, t, o0, o1);

    // Alvos de posição: empurrar para o lado negativo (menor) ou positivo (maior)
    bool pushNeg = false, pushPos = false;
    float negTarget = 0.0f, posTarget = 0.0f;
    for (int a = a0; a <= a1; ++a) {
        for (int o = o0; o <= o1; ++o) {
            int x = (axis == 0) ? a : o;
            int y = (axis == 0) ? o : a;
            if (!map.IsSolid(x, y, gateClosed)) continue;
            float tileLow = static_cast<float>(a) * t;
            float tileCenter = tileLow + t * 0.5f;
            if (rat.position[axis] < tileCenter) {
                float target = tileLow - halfSize;
                negTarget = pushNeg ? std::min(negTarget, target) : target;
                pushNeg = true;
            } else {
                float target = tileLow + t + halfSize;
                posTarget = pushPos ? std::max(posTarget, target) : target;
                pushPos = true;
            }
        }
    }
    if (!pushNeg && !pushPos) return false;

    // Paredes dos dois lados (não deveria acontecer): fica a menor correção
    if (pushNeg && pushPos) {
        float dNeg = rat.position[axis] - negTarget, dPos = posTarget - rat.position[axis];
        (dNeg <= dPos ? pushPos : pushNeg) = false;
    }

    float& v = rat.velocity[axis];
    if (pushNeg) {
        rat.position[axis] = negTarget;
        if (v > 0.0f) { v = -v; return true; }
    } else {
        rat.position[axis] = posTarget;
        if (v < 0.0f) { v = -v; return true; }
    }
    return false;
}

int ResolvePair(Rat& a, Rat& b, float halfSize, bool& bounced)
{
    bounced = false;
    glm::vec2 delta = b.position - a.position;
    float overlapX = 2.0f * halfSize - std::fabs(delta.x);
    float overlapY = 2.0f * halfSize - std::fabs(delta.y);
    if (overlapX <= 0.0f || overlapY <= 0.0f) return -1;

    int axis = (overlapX < overlapY) ? 0 : 1;
    float overlap = (axis == 0) ? overlapX : overlapY;
    float normal = (delta[axis] >= 0.0f) ? 1.0f : -1.0f; // de a para b

    a.position[axis] -= normal * overlap * 0.5f;
    b.position[axis] += normal * overlap * 0.5f;

    // Só rebate se estiverem se aproximando; se já se afastam, basta separar
    float approaching = (b.velocity[axis] - a.velocity[axis]) * normal;
    if (approaching < 0.0f) {
        std::swap(a.velocity[axis], b.velocity[axis]);
        bounced = true;
    }
    return axis;
}

} // namespace physics

Race::Race(const RaceConfig& cfg, const TileMap& tileMap) : config(cfg), map(tileMap)
{
    Reset(config.seed);
}

std::vector<glm::vec2> Race::PickSpawnPositions(const TileMap& map, float ratSize,
                                                const std::vector<glm::ivec2>& cells, int maxCount)
{
    std::vector<glm::vec2> chosen;
    const glm::vec2 half(ratSize * 0.5f);
    // Candidatos numa grade de meio tile: canto inferior esquerdo, meios de
    // aresta e centro de cada célula (empacota melhor ratos maiores que um tile)
    const glm::vec2 offsets[4] = {{0.0f, 0.0f}, {0.5f, 0.0f}, {0.0f, 0.5f}, {0.5f, 0.5f}};
    for (const glm::ivec2& cell : cells) {
        for (const glm::vec2& offset : offsets) {
            if (static_cast<int>(chosen.size()) >= maxCount) return chosen;
            glm::vec2 point = (glm::vec2(cell) + offset) * map.tileSize;
            Rect candidate{point, half};
            if (OverlapsTile(map, candidate, true, Tile::Goal)) continue;
            bool free = std::none_of(chosen.begin(), chosen.end(),
                                     [&](const glm::vec2& p) { return Overlaps(candidate, Rect{p, half}); });
            if (free) chosen.push_back(point);
        }
    }
    return chosen;
}

void Race::Reset(std::uint32_t seed)
{
    config.seed = seed;
    rng.seed(seed);

    phase = RacePhase::Countdown;
    countdownRemaining = config.countdown;
    accumulator = 0.0f;
    elapsed = 0.0f;
    winner = -1;
    bounceCount = 0;

    // Ordem embaralhada para variar a largada; se não couberem todos, volta à
    // ordem natural, que Validate garante comportar ratCount.
    std::vector<glm::ivec2> cells = map.CellsOfType(Tile::Spawn);
    std::vector<glm::ivec2> shuffled = cells;
    std::shuffle(shuffled.begin(), shuffled.end(), rng);
    std::vector<glm::vec2> positions = PickSpawnPositions(map, config.ratSize, shuffled, config.ratCount);
    if (static_cast<int>(positions.size()) < config.ratCount)
        positions = PickSpawnPositions(map, config.ratSize, cells, config.ratCount);

    const float minAxis = DegToRad(config.minAxisAngleDeg);
    std::uniform_int_distribution<int> quadrantDist(0, 3);
    std::uniform_real_distribution<float> localDist(minAxis, HALF_PI - minAxis);

    rats.clear();
    const int count = std::min(config.ratCount, static_cast<int>(positions.size()));
    for (int i = 0; i < count; ++i) {
        Rat rat;
        rat.colorName = RAT_STYLES[i].name;
        rat.color = RAT_STYLES[i].color;
        rat.position = positions[static_cast<std::size_t>(i)];
        rat.speed = config.speed * config.SpeedFactor(i);
        float angle = static_cast<float>(quadrantDist(rng)) * HALF_PI + localDist(rng);
        rat.velocity = {std::cos(angle) * rat.speed, std::sin(angle) * rat.speed};
        rats.push_back(rat);
    }

    if (countdownRemaining <= 0.0f) StartNow();
}

void Race::StartNow()
{
    if (phase != RacePhase::Countdown) return;
    countdownRemaining = 0.0f;
    phase = RacePhase::Running;
}

void Race::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) return;
    deltaTime = std::min(deltaTime, MAX_FRAME_TIME);

    if (phase == RacePhase::Countdown) {
        countdownRemaining -= deltaTime;
        if (countdownRemaining > 0.0f) return;
        deltaTime = -countdownRemaining; // sobra do frame vai para a corrida
        StartNow();
    }

    if (phase != RacePhase::Running) return;

    accumulator += deltaTime;
    while (accumulator >= config.fixedTimeStep && phase == RacePhase::Running) {
        Step(config.fixedTimeStep);
        accumulator -= config.fixedTimeStep;
    }
}

void Race::Bounce(Rat& rat)
{
    ++bounceCount;
    const float noise = DegToRad(config.collisionNoiseDeg);
    glm::vec2 v = rat.velocity;
    if (noise > 0.0f) {
        std::uniform_real_distribution<float> noiseDist(-noise, noise);
        v = physics::Rotate(v, noiseDist(rng));
    }
    rat.velocity = physics::NormalizeDirection(v, rat.speed, DegToRad(config.minAxisAngleDeg));
}

void Race::Step(float dt)
{
    if (phase != RacePhase::Running) return;

    const float half = config.ratSize * 0.5f;
    const bool gateClosed = IsGateClosed();

    // Paredes: um eixo por vez, para não enroscar nas quinas
    for (Rat& rat : rats) {
        bool bounced = false;
        for (int axis = 0; axis < 2; ++axis) {
            rat.position[axis] += rat.velocity[axis] * dt;
            bounced |= physics::ResolveTiles(rat, half, map, gateClosed, axis);
        }
        if (bounced) Bounce(rat);
    }

    // Ratos entre si; quem for empurrado para dentro de uma parede é tirado no mesmo eixo
    for (std::size_t i = 0; i < rats.size(); ++i) {
        for (std::size_t j = i + 1; j < rats.size(); ++j) {
            bool pairBounced = false;
            int axis = physics::ResolvePair(rats[i], rats[j], half, pairBounced);
            if (axis < 0) continue;
            bool wallI = physics::ResolveTiles(rats[i], half, map, gateClosed, axis);
            bool wallJ = physics::ResolveTiles(rats[j], half, map, gateClosed, axis);
            if (pairBounced || wallI) Bounce(rats[i]);
            if (pairBounced || wallJ) Bounce(rats[j]);
        }
    }

    elapsed += dt;

    // Vence quem tiver a maior área sobre o objetivo neste passo
    // (desempate justo, independente da ordem dos ratos).
    float bestArea = 0.0f;
    for (std::size_t i = 0; i < rats.size(); ++i) {
        float area = GoalOverlap(rats[i]);
        if (area > bestArea) {
            bestArea = area;
            winner = static_cast<int>(i);
        }
    }
    if (winner >= 0) {
        phase = RacePhase::Finished;
        for (Rat& rat : rats) rat.velocity = glm::vec2(0.0f);
    }
}

float Race::GoalOverlap(const Rat& rat) const
{
    const Rect r = GetRatRect(rat);
    int x0, x1, y0, y1;
    CellRange(r.Min().x, r.Max().x, map.tileSize, x0, x1);
    CellRange(r.Min().y, r.Max().y, map.tileSize, y0, y1);
    float area = 0.0f;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (map.At(x, y) == Tile::Goal) area += OverlapArea(r, map.TileRect(x, y));
    return area;
}

Rect Race::GetRatRect(const Rat& rat) const
{
    return {rat.position, glm::vec2(config.ratSize * 0.5f)};
}
