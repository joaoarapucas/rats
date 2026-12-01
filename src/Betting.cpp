#include "Betting.h"

#include <algorithm>
#include <cmath>

std::vector<float> RollSpeedFactors(int count, float spread, std::mt19937& rng)
{
    if (!std::isfinite(spread)) spread = 0.0f;
    spread = std::clamp(spread, 0.0f, 0.9f);
    std::uniform_real_distribution<float> dist(1.0f - spread, 1.0f + spread);
    std::vector<float> factors;
    for (int i = 0; i < count; ++i) factors.push_back(spread > 0.0f ? dist(rng) : 1.0f);
    return factors;
}

namespace {

float OddFor(double p, double houseEdge)
{
    // A tolerância relativa evita que 100/p = 10499.9999... (deveria ser 10500) perca um centavo
    double cents = 100.0 * (1.0 - houseEdge) / p;
    double odd = std::floor(cents * (1.0 + 1e-9)) / 100.0;
    return std::max(MIN_ODD, static_cast<float>(odd));
}

float ClampEdge(float houseEdge)
{
    if (!std::isfinite(houseEdge)) houseEdge = 0.0f;
    return std::clamp(houseEdge, 0.0f, 0.5f);
}

} // namespace

OddsTable ComputeOdds(const std::vector<int>& wins, float houseEdge)
{
    houseEdge = ClampEdge(houseEdge);

    OddsTable table;
    table.wins = wins;
    for (int w : wins) table.samples += std::max(w, 0);

    const double n = static_cast<double>(wins.size());
    for (int w : wins) {
        double p = (static_cast<double>(std::max(w, 0)) + 1.0) / (static_cast<double>(table.samples) + n);
        table.probability.push_back(static_cast<float>(p));
        table.odds.push_back(OddFor(p, houseEdge));
    }
    return table;
}

OddsTable OddsFromProbabilities(const std::vector<float>& probability, float houseEdge)
{
    houseEdge = ClampEdge(houseEdge);
    float floorP = 0.0f;
    for (float p : probability)
        if (std::isfinite(p) && p > 0.0f && (floorP == 0.0f || p < floorP)) floorP = p;
    if (floorP == 0.0f) floorP = probability.empty() ? 1.0f : 1.0f / static_cast<float>(probability.size());

    OddsTable table;
    for (float p : probability) {
        if (!std::isfinite(p) || p <= 0.0f) p = floorP;
        p = std::min(p, 1.0f);
        table.probability.push_back(p);
        table.odds.push_back(OddFor(static_cast<double>(p), houseEdge));
    }
    return table;
}

std::vector<float> HistoryProbabilities(const std::vector<int>& wins, int races)
{
    std::vector<float> p;
    const double n = static_cast<double>(wins.size());
    int total = 0;
    for (int w : wins) total += std::max(w, 0);
    const double denom = static_cast<double>(std::max(races, total)) + n;
    for (int w : wins) p.push_back(static_cast<float>((static_cast<double>(std::max(w, 0)) + 1.0) / denom));
    return p;
}

std::vector<float> BlendProbabilities(const std::vector<float>& a, const std::vector<float>& b, float weightA)
{
    if (a.size() != b.size()) return a;
    if (!std::isfinite(weightA)) weightA = 1.0f;
    weightA = std::clamp(weightA, 0.0f, 1.0f);
    std::vector<float> out;
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        float v = weightA * a[i] + (1.0f - weightA) * b[i];
        if (!std::isfinite(v) || v < 0.0f) v = 0.0f;
        out.push_back(v);
        sum += v;
    }
    if (sum > 0.0)
        for (float& v : out) v = static_cast<float>(v / sum);
    return out;
}

int Payout(int stake, float odd)
{
    if (stake <= 0 || !std::isfinite(odd) || odd <= 0.0f) return 0;
    // Odds têm 2 casas: em centavos inteiros a conta é exata (2.30f = 2.2999999 vira 230)
    const long long cents = std::llround(static_cast<double>(odd) * 100.0);
    return static_cast<int>(static_cast<long long>(stake) * cents / 100);
}

bool Wallet::RefillIfBroke()
{
    if (balance > 0) return false;
    balance = startingBalance;
    return true;
}
