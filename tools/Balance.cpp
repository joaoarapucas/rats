// Ferramenta de balanceamento dos bastidores (sem OpenGL).
//
// Para cada mapa, sorteia um elenco, estima por Monte Carlo a chance de vitória
// de cada rato e repete com cada ação de capanga aplicada em cada alvo. Imprime,
// por ação, a variação média da chance do alvo e o ganho esperado de uma aposta
// no teto (odds travadas antes da ação), para comparar com o custo da ação.
//
// Uso: rats_balance [--samples N] [--seed S] [--stake N] [--threads N] [mapa.txt ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Interventions.h"
#include "RacePlanner.h"
#include "Roster.h"
#include "TileMap.h"

namespace {

struct Options
{
    int samples = 300;
    std::uint32_t seed = 1;
    int stake = 150;
    int threads = 0;
    float houseEdge = 0.05f;
    std::vector<std::string> maps;
};

bool Parse(int argc, char** argv, Options& o)
{
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        auto next = [&](long& out) {
            if (i + 1 >= argc) return false;
            char* end = nullptr;
            out = std::strtol(argv[++i], &end, 10);
            return end && *end == '\0';
        };
        long v = 0;
        if (std::strcmp(a, "--samples") == 0) {
            if (!next(v) || v < 10) return false;
            o.samples = static_cast<int>(v);
        } else if (std::strcmp(a, "--seed") == 0) {
            if (!next(v) || v < 0) return false;
            o.seed = static_cast<std::uint32_t>(v);
        } else if (std::strcmp(a, "--stake") == 0) {
            if (!next(v) || v < 1) return false;
            o.stake = static_cast<int>(v);
        } else if (std::strcmp(a, "--threads") == 0) {
            if (!next(v) || v < 0) return false;
            o.threads = static_cast<int>(v);
        } else if (a[0] == '-') {
            return false;
        } else {
            o.maps.push_back(a);
        }
    }
    if (o.maps.empty()) o.maps = {"maps/dvd.txt", "maps/pista.txt", "maps/funil.txt", "maps/cruz.txt"};
    return true;
}

// Chance de vitória (sem suavização) de cada rato com a configuração dada.
std::vector<double> WinRates(const RaceConfig& cfg, const TileMap& map, const DurationWindow& window,
                             std::uint32_t seed, const Options& o, int& accepted)
{
    PlanOptions opt;
    opt.targetSamples = o.samples;
    opt.maxAttempts = o.samples * 20;
    opt.timeBudget = 600.0;
    opt.threads = o.threads;
    RacePlan plan = PlanRace(cfg, map, window, seed, opt);
    accepted = plan.accepted;
    std::vector<double> p(static_cast<std::size_t>(cfg.ratCount), 0.0);
    if (plan.accepted <= 0) return p;
    for (std::size_t i = 0; i < p.size(); ++i)
        p[i] = static_cast<double>(plan.odds.wins[i]) / static_cast<double>(plan.accepted);
    return p;
}

// Odd travada para a probabilidade de mercado (aqui, a própria simulação).
double LockedOdd(double p, float edge)
{
    p = std::max(p, 1.0 / 400.0);
    return std::max(static_cast<double>(MIN_ODD), std::floor(100.0 * (1.0 - edge) / p) / 100.0);
}

RaceEffects EffectFor(Action action, int target, int n)
{
    RaceEffects fx(n);
    const std::size_t t = static_cast<std::size_t>(target);
    switch (action) {
    case Action::Steroids: fx.speedMul[t] = STEROIDS_SPEED; break;
    case Action::Fatten:
        fx.sizeMul[t] = FATTEN_SIZE;
        fx.speedMul[t] = FATTEN_SPEED;
        break;
    case Action::Shrink:
        fx.sizeMul[t] = SHRINK_SIZE;
        fx.speedMul[t] = SHRINK_SPEED;
        break;
    case Action::BadCheese: fx.badCheese[t] = true; break;
    case Action::Trip: fx.speedMul[t] = TRIP_SPEED; break;
    case Action::Trap: fx.traps[t] = TRAPS_PER_PURCHASE; break;
    case Action::Sleeper:
        fx.sleeper[t] = true;
        fx.sleeperAt[t] = 0.375f; // meio da faixa sorteada
        break;
    case Action::Dossier: break;
    }
    return fx;
}

void RunMap(const std::string& path, const Options& o)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return;
    }
    const DurationWindow window = map.hasDuration ? map.duration : DurationWindow{};
    const auto roster = GenerateRoster(6, o.seed);
    RaceConfig base;
    base.countdown = 0.0f;
    const RaceConfig rosterCfg = RosterConfig(base, roster, map);
    const std::string invalid = rosterCfg.Validate(map);
    if (!invalid.empty()) {
        std::fprintf(stderr, "%s: elenco invalido: %s\n", path.c_str(), invalid.c_str());
        return;
    }

    int accepted = 0;
    const std::vector<double> before = WinRates(rosterCfg, map, window, o.seed * 7919u + 1u, o, accepted);
    std::printf("\n%s (%s, faixa %.0f-%.0f s, %d amostras)\n", path.c_str(), map.name.c_str(), window.min, window.max,
                accepted);
    std::printf("  elenco:");
    for (std::size_t i = 0; i < roster.size(); ++i)
        std::printf("  %s vel%.2f tam%.2f des%d far%d p=%.2f", RatColorName(static_cast<int>(i)), roster[i].speed,
                    roster[i].size, roster[i].clumsy, roster[i].nose, before[i]);
    std::printf("\n");
    std::printf("  %-13s %5s  %9s  %9s  %13s  %13s\n", "acao", "custo", "dp alvo", "p alvo x", "EV no alvo",
                "EV outro medio");

    for (int a = 1; a < ACTION_COUNT; ++a) {
        const Action action = static_cast<Action>(a);
        const ActionInfo& info = GetActionInfo(action);
        double dp = 0.0, ratio = 0.0, evTarget = 0.0, evOther = 0.0;
        int counted = 0;
        for (int target = 0; target < rosterCfg.ratCount; ++target) {
            RaceConfig cfg = ApplyEffects(rosterCfg, EffectFor(action, target, rosterCfg.ratCount), map,
                                          o.seed + static_cast<std::uint32_t>(target), window.min);
            int acc = 0;
            const std::vector<double> after =
                WinRates(cfg, map, window, o.seed * 7919u + 1u, o, acc); // mesmas seeds: menos ruído
            if (acc <= 0) continue;
            const std::size_t t = static_cast<std::size_t>(target);
            ++counted;
            dp += after[t] - before[t];
            ratio += (after[t] + 1e-3) / (before[t] + 1e-3);
            // Aposta no teto com a odd travada antes da ação
            evTarget += o.stake * (LockedOdd(before[t], o.houseEdge) * after[t] - 1.0) -
                        o.stake * (LockedOdd(before[t], o.houseEdge) * before[t] - 1.0);
            // Média nos outros (o máximo de estimativas ruidosas seria sempre positivo)
            double sum = 0.0;
            for (std::size_t j = 0; j < after.size(); ++j) {
                if (j == t) continue;
                sum += o.stake * LockedOdd(before[j], o.houseEdge) * (after[j] - before[j]);
            }
            evOther += sum / static_cast<double>(after.size() - 1);
        }
        if (counted == 0) continue;
        const double c = static_cast<double>(counted);
        std::printf("  %-13s %5d  %+8.1fpp  %9.2f  %+13.1f  %+13.1f\n", info.name, info.cost, 100.0 * dp / c,
                    ratio / c, evTarget / c, evOther / c);
    }
    std::fflush(stdout);
}

} // namespace

int main(int argc, char** argv)
{
    Options o;
    if (!Parse(argc, argv, o)) {
        std::fprintf(stderr, "Uso: %s [--samples N] [--seed S] [--stake N] [--threads N] [mapa.txt ...]\n", argv[0]);
        return EXIT_FAILURE;
    }
    std::printf("Balanceamento dos bastidores: %d amostras por cenario, aposta de %d, seed %u\n", o.samples, o.stake,
                o.seed);
    std::printf("EV no alvo: ganho esperado de apostar no alvo (odd travada) por causa da acao.\n"
                "EV outro medio: ganho esperado medio apostando em outro rato (sabotagem).\n"
                "Sonifero mostrado como se sempre fizesse efeito (na pratica, metade).\n");
    for (const std::string& path : o.maps) RunMap(path, o);
    return EXIT_SUCCESS;
}
