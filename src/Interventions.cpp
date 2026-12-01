#include "Interventions.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <queue>

namespace {

const ActionInfo ACTIONS[ACTION_COUNT] = {
    {Action::Dossier,   "DOSSIE",       "REVELA DES FAR VEL E GUARDA", 10,  false, false, false, 0, false},
    {Action::Steroids,  "ANABOLIZANTE", "+18% VEL NESTA CORRIDA",      40,  true,  true,  true,  1, false},
    {Action::Fatten,    "ENGORDAR",     "+40% TAMANHO E -10% VEL",     30,  true,  true,  true,  1, false},
    {Action::Shrink,    "ENCOLHER",     "-30% TAMANHO E +6% VEL",      30,  true,  true,  true,  1, false},
    {Action::BadCheese, "QUEIJO PODRE", "-7% VEL SEM FARO E SEM RUMO", 40,  true,  true,  true,  1, false},
    {Action::Trip,      "RASTEIRA",     "-8% VEL ATE O FIM",           50,  true,  true,  true,  1, false},
    {Action::Trap,      "RATOEIRA",     "2 ARMADILHAS NA CHEGADA DELE", 15, true,  false, false, 1, false},
    {Action::Sleeper,   "SONIFERO",     "50% DE COCHILAR 4 S",         80,  true,  true,  false, 2, true},
};

std::string Name(int rat)
{
    std::string s = RatColorName(rat);
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

const ActionInfo& GetActionInfo(Action action)
{
    int i = std::clamp(static_cast<int>(action), 0, ACTION_COUNT - 1);
    return ACTIONS[i];
}

RaceEffects::RaceEffects(int ratCount)
{
    const std::size_t n = static_cast<std::size_t>(std::max(0, ratCount));
    speedMul.assign(n, 1.0f);
    sizeMul.assign(n, 1.0f);
    badCheese.assign(n, false);
    sleeper.assign(n, false);
    sleeperAt.assign(n, 0.0f);
    traps.assign(n, 0);
}

RaceEffects CombineEffects(const std::vector<RaceEffects>& all, int ratCount)
{
    RaceEffects out(ratCount);
    const auto get = [](const auto& v, std::size_t i, auto fallback) { return i < v.size() ? v[i] : fallback; };
    for (const RaceEffects& fx : all) {
        for (std::size_t i = 0; i < out.speedMul.size(); ++i) {
            out.speedMul[i] *= get(fx.speedMul, i, 1.0f);
            out.sizeMul[i] *= get(fx.sizeMul, i, 1.0f);
            out.badCheese[i] = out.badCheese[i] || get(fx.badCheese, i, false);
            out.traps[i] += get(fx.traps, i, 0);
            if (!out.sleeper[i] && get(fx.sleeper, i, false)) {
                out.sleeper[i] = true;
                out.sleeperAt[i] = get(fx.sleeperAt, i, 0.0f);
            }
        }
    }
    return out;
}

Backstage::Backstage(std::vector<bool> guards, std::uint32_t seed, bool isLastRace, int maxActionCount)
    : houseGuards(std::move(guards)), rng(seed), lastRace(isLastRace), maxActions(std::max(0, maxActionCount))
{
    const std::size_t n = houseGuards.size();
    revealed.assign(n, false);
    caught.assign(n, false);
    done.assign(ACTION_COUNT, std::vector<bool>(n, false));
    effects = RaceEffects(static_cast<int>(n));
}

bool Backstage::Done(Action action, int target) const
{
    if (target < 0 || target >= RatCount()) return false;
    return done[static_cast<std::size_t>(action)][static_cast<std::size_t>(target)];
}

bool Backstage::Revealed(int rat) const
{
    return rat >= 0 && rat < RatCount() && revealed[static_cast<std::size_t>(rat)];
}

bool Backstage::KnownGuarded(int rat) const
{
    if (rat < 0 || rat >= RatCount()) return false;
    const std::size_t i = static_cast<std::size_t>(rat);
    return caught[i] || (revealed[i] && houseGuards[i]);
}

bool Backstage::IsHouseGuarded(int rat) const
{
    return rat >= 0 && rat < RatCount() && houseGuards[static_cast<std::size_t>(rat)];
}

std::string Backstage::CanBuy(Action action, int target, int balance) const
{
    const ActionInfo& info = GetActionInfo(action);
    if (target < 0 || target >= RatCount()) return "RATO INVALIDO";
    if (Done(action, target)) return "JA FEITO NESTE RATO";
    if (info.forbiddenLastRace && lastRace) return "PROIBIDO NA ULTIMA CORRIDA";
    if (info.countsAsAction && actionsUsed >= maxActions) return "SEM ACOES NESTA CORRIDA";
    if (balance < info.cost) return "SALDO INSUFICIENTE";
    return "";
}

PurchaseResult Backstage::Buy(Action action, int target, int balance, std::vector<RosterRat>& roster)
{
    PurchaseResult result;
    std::string reason = CanBuy(action, target, balance);
    if (!reason.empty()) {
        result.message = reason;
        return result;
    }
    const ActionInfo& info = GetActionInfo(action);
    const std::size_t t = static_cast<std::size_t>(target);
    const std::string who = Name(target);

    result.accepted = true;
    result.cost = info.cost;
    spent += info.cost;
    done[static_cast<std::size_t>(action)][t] = true;
    if (info.countsAsAction) ++actionsUsed;

    if (info.guardable && houseGuards[t]) {
        result.blocked = true;
        result.fine = std::min(info.cost * info.fineMultiplier, std::max(0, balance - info.cost));
        fines += result.fine;
        caught[t] = true;
        result.message = "FLAGRADO: " + who + " TEM GUARDA. MULTA " + std::to_string(result.fine);
        return result;
    }

    switch (action) {
    case Action::Dossier:
        revealed[t] = true;
        result.message = "DOSSIE DE " + who + " LIBERADO";
        return result;
    case Action::Steroids: effects.speedMul[t] *= STEROIDS_SPEED; break;
    case Action::Fatten:
        effects.sizeMul[t] *= FATTEN_SIZE;
        effects.speedMul[t] *= FATTEN_SPEED;
        break;
    case Action::Shrink:
        effects.sizeMul[t] *= SHRINK_SIZE;
        effects.speedMul[t] *= SHRINK_SPEED;
        break;
    case Action::BadCheese: effects.badCheese[t] = true; break;
    case Action::Trip:
        if (t < roster.size()) roster[t].speedMod *= TRIP_SPEED;
        break;
    case Action::Trap: effects.traps[t] += TRAPS_PER_PURCHASE; break;
    case Action::Sleeper: {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        effects.sleeper[t] = unit(rng) < SLEEPER_CHANCE;
        effects.sleeperAt[t] = 0.15f + 0.45f * unit(rng);
        break;
    }
    }
    anyEffect = true;
    if (info.reported) news.push_back(std::string(info.name) + " EM " + who);
    result.message = std::string("FEITO: ") + info.name + " EM " + who;
    return result;
}

std::vector<bool> PickHouseGuards(const std::vector<float>& probability, std::mt19937& rng)
{
    const std::size_t n = probability.size();
    std::vector<bool> guards(n, false);
    if (n == 0) return guards;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const int count = std::min<int>(static_cast<int>(n), unit(rng) < 0.5f ? 1 : 2);
    for (int k = 0; k < count; ++k) {
        double total = 0.0;
        for (std::size_t i = 0; i < n; ++i)
            if (!guards[i]) total += std::max(1e-4f, std::isfinite(probability[i]) ? probability[i] : 0.0f);
        double pick = static_cast<double>(unit(rng)) * total;
        std::size_t chosen = n;
        for (std::size_t i = 0; i < n; ++i) {
            if (guards[i]) continue;
            chosen = i;
            pick -= std::max(1e-4f, std::isfinite(probability[i]) ? probability[i] : 0.0f);
            if (pick <= 0.0) break;
        }
        if (chosen < n) guards[chosen] = true;
    }
    return guards;
}

std::vector<glm::vec2> PickTrapPositions(const TileMap& map, int count, std::mt19937& rng)
{
    std::vector<glm::vec2> out;
    if (count <= 0 || map.width <= 0 || map.height <= 0) return out;

    // Distância (em passos de célula) até o objetivo, pelo chão com o portão aberto
    const int w = map.width, h = map.height;
    std::vector<int> dist(static_cast<std::size_t>(w * h), -1);
    std::queue<glm::ivec2> frontier;
    for (const glm::ivec2& g : map.CellsOfType(Tile::Goal)) {
        dist[static_cast<std::size_t>(g.y * w + g.x)] = 0;
        frontier.push(g);
    }
    const glm::ivec2 steps[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (!frontier.empty()) {
        glm::ivec2 c = frontier.front();
        frontier.pop();
        for (const glm::ivec2& s : steps) {
            glm::ivec2 n = c + s;
            if (n.x < 0 || n.y < 0 || n.x >= w || n.y >= h || map.IsSolid(n.x, n.y, false)) continue;
            int& d = dist[static_cast<std::size_t>(n.y * w + n.x)];
            if (d >= 0) continue;
            d = dist[static_cast<std::size_t>(c.y * w + c.x)] + 1;
            frontier.push(n);
        }
    }

    std::vector<glm::ivec2> preferred, fallback;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (map.At(x, y) != Tile::Floor) continue;
            const int d = dist[static_cast<std::size_t>(y * w + x)];
            if (d < 0) continue;
            (d >= TRAP_MIN_STEPS && d <= TRAP_MAX_STEPS ? preferred : fallback).push_back({x, y});
        }
    }
    std::shuffle(preferred.begin(), preferred.end(), rng);
    std::shuffle(fallback.begin(), fallback.end(), rng);
    preferred.insert(preferred.end(), fallback.begin(), fallback.end());
    for (std::size_t i = 0; i < preferred.size() && static_cast<int>(out.size()) < count; ++i)
        out.push_back(map.TileRect(preferred[i].x, preferred[i].y).center);
    return out;
}

RaceConfig ApplyEffects(const RaceConfig& rosterConfig, const RaceEffects& effects, const TileMap& map,
                        std::uint32_t seed, float minDuration)
{
    RaceConfig cfg = rosterConfig;
    const int n = cfg.ratCount;
    if (cfg.speedFactors.size() != static_cast<std::size_t>(n)) cfg.speedFactors.assign(static_cast<std::size_t>(n), 1.0f);
    if (cfg.traits.size() != static_cast<std::size_t>(n)) cfg.traits.assign(static_cast<std::size_t>(n), RatTraits{});
    if (!std::isfinite(minDuration) || minDuration <= 0.0f) minDuration = 10.0f;

    std::mt19937 rng(seed);
    cfg.traps.clear();
    cfg.trapStun = TRAP_STUN;
    cfg.trapSize = map.tileSize * TRAP_SIZE_TILES;
    const auto get = [](const auto& v, int i, auto fallback) {
        return (i < static_cast<int>(v.size())) ? v[static_cast<std::size_t>(i)] : fallback;
    };
    for (int i = 0; i < n; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        cfg.speedFactors[k] = std::clamp(cfg.speedFactors[k] * get(effects.speedMul, i, 1.0f), 0.3f, 3.0f);
        RatTraits& t = cfg.traits[k];
        t.sizeFactor = std::clamp(t.sizeFactor * get(effects.sizeMul, i, 1.0f), 0.3f, 2.0f);
        if (get(effects.badCheese, i, false)) {
            t.noiseDeg = BAD_CHEESE_NOISE_DEG;
            t.homingDeg = 0.0f;
            cfg.speedFactors[k] = std::clamp(cfg.speedFactors[k] * BAD_CHEESE_SPEED, 0.3f, 3.0f);
        }
        if (get(effects.sleeper, i, false)) {
            t.stunAt = get(effects.sleeperAt, i, 0.3f) * minDuration;
            t.stunDuration = SLEEPER_DURATION;
        }
        const int trapCount = get(effects.traps, i, 0);
        for (const glm::vec2& p : PickTrapPositions(map, trapCount, rng)) cfg.traps.push_back({p, i});
    }
    FitSizesToMap(cfg, map);
    return cfg;
}
