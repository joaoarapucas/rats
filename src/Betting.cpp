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

OddsTable ComputeOdds(const std::vector<int>& wins, float houseEdge)
{
    if (!std::isfinite(houseEdge)) houseEdge = 0.0f;
    houseEdge = std::clamp(houseEdge, 0.0f, 0.5f);

    OddsTable table;
    table.wins = wins;
    for (int w : wins) table.samples += std::max(w, 0);

    const double n = static_cast<double>(wins.size());
    for (int w : wins) {
        double p = (static_cast<double>(std::max(w, 0)) + 1.0) / (static_cast<double>(table.samples) + n);
        // A tolerância relativa evita que 100/p = 10499.9999... (deveria ser 10500) perca um centavo
        double cents = 100.0 * (1.0 - houseEdge) / p;
        double odd = std::floor(cents * (1.0 + 1e-9)) / 100.0;
        table.probability.push_back(static_cast<float>(p));
        table.odds.push_back(std::max(MIN_ODD, static_cast<float>(odd)));
    }
    return table;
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
