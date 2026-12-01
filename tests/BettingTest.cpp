// Testes de odds, pagamento e carteira.
#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "Betting.h"
#include "TestCheck.h"

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

void TestRollSpeedFactors()
{
    std::mt19937 rng(1);
    auto f = RollSpeedFactors(8, 0.15f, rng);
    CHECK(f.size() == 8);
    bool inRange = true, varied = false;
    for (float x : f) {
        inRange &= x >= 0.85f && x <= 1.15f;
        varied |= std::fabs(x - f[0]) > 1e-4f;
    }
    CHECK(inRange);
    CHECK(varied);

    // Mesma seed, mesmos fatores
    std::mt19937 a(7), b(7);
    CHECK(RollSpeedFactors(5, 0.2f, a) == RollSpeedFactors(5, 0.2f, b));

    // Spread zero: todos 1; spread absurdo é limitado
    std::mt19937 r(3);
    for (float x : RollSpeedFactors(4, 0.0f, r)) CHECK(x == 1.0f);
    for (float x : RollSpeedFactors(50, 5.0f, r)) CHECK(x >= 0.1f - 1e-6f && x <= 1.9f + 1e-6f);
    for (float x : RollSpeedFactors(4, std::numeric_limits<float>::quiet_NaN(), r)) CHECK(x == 1.0f);
    CHECK(RollSpeedFactors(0, 0.1f, r).empty());
}

void TestComputeOdds()
{
    // 100 amostras: 50 / 30 / 15 / 5 / 0
    OddsTable t = ComputeOdds({50, 30, 15, 5, 0}, 0.0f);
    CHECK(t.samples == 100);
    CHECK(t.wins.size() == 5 && t.odds.size() == 5 && t.probability.size() == 5);

    // Laplace: (w + 1) / (100 + 5)
    CHECK(Near(t.probability[0], 51.0f / 105.0f));
    CHECK(Near(t.probability[4], 1.0f / 105.0f));
    float sum = 0.0f;
    for (float p : t.probability) sum += p;
    CHECK(Near(sum, 1.0f));

    // Mais vitórias -> odd menor (estritamente, aqui)
    for (std::size_t i = 0; i + 1 < t.odds.size(); ++i) CHECK(t.odds[i] < t.odds[i + 1]);
    // Quem não venceu nenhuma tem odd finita
    CHECK(std::isfinite(t.odds[4]) && Near(t.odds[4], 105.0f));
    // Odd sem margem = 1/p truncada em centésimos
    CHECK(Near(t.odds[0], std::floor(100.0f * 105.0f / 51.0f) / 100.0f));

    // Margem da casa reduz todas as odds; sem truncamento, soma de 1/odd = 1/(1 - margem)
    OddsTable withEdge = ComputeOdds({50, 30, 15, 5, 0}, 0.05f);
    double inverse = 0.0;
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK(withEdge.odds[i] < t.odds[i]);
        inverse += 1.0 / withEdge.odds[i];
    }
    CHECK(inverse >= 1.0 / 0.95 - 1e-6);           // truncar só aumenta 1/odd
    CHECK(inverse < 1.0 / 0.95 + 0.01);

    // Sem amostras: odds iguais
    OddsTable empty = ComputeOdds({0, 0, 0, 0}, 0.0f);
    CHECK(empty.samples == 0);
    for (float o : empty.odds) CHECK(Near(o, 4.0f));

    // Favorito absoluto não paga menos que o mínimo
    OddsTable sure = ComputeOdds({100000, 0}, 0.5f);
    CHECK(Near(sure.odds[0], MIN_ODD));

    // Margem fora da faixa é limitada; vitórias negativas contam como 0
    OddsTable clamped = ComputeOdds({10, 10}, 3.0f);
    CHECK(Near(clamped.odds[0], 1.01f)); // margem 0.5: 0.5 / 0.5 = 1.0 -> mínimo
    OddsTable negative = ComputeOdds({-5, 3}, 0.0f);
    CHECK(negative.samples == 3);
    CHECK(Near(negative.probability[0], 1.0f / 5.0f));
}

void TestPayout()
{
    CHECK(Payout(10, 2.30f) == 23);   // 2.30f = 2.2999999...; não pode virar 22
    CHECK(Payout(10, 3.45f) == 34);   // trunca
    CHECK(Payout(7, 1.01f) == 7);
    CHECK(Payout(100, 105.0f) == 10500);
    CHECK(Payout(0, 5.0f) == 0);
    CHECK(Payout(-3, 5.0f) == 0);
    CHECK(Payout(10, std::numeric_limits<float>::quiet_NaN()) == 0);
    CHECK(Payout(10, -2.0f) == 0);

    // Todas as odds de 2 casas com aposta 100 dão o valor exato
    bool exact = true;
    for (int cents = 101; cents <= 10000; ++cents)
        exact &= Payout(100, static_cast<float>(cents) / 100.0f) == cents;
    CHECK(exact);
}

void TestWallet()
{
    Wallet w;
    CHECK(w.balance == 100 && w.startingBalance == 100);
    CHECK(!w.RefillIfBroke());
    w.balance = 3;
    CHECK(!w.RefillIfBroke() && w.balance == 3);
    w.balance = 0;
    CHECK(w.RefillIfBroke() && w.balance == 100);
    w.startingBalance = 250;
    w.balance = -1;
    CHECK(w.RefillIfBroke() && w.balance == 250);
}

void TestProbabilityHelpers()
{
    // Odds a partir de probabilidades: mesmo arredondamento de ComputeOdds
    const std::vector<int> wins = {3, 0, 7};
    OddsTable fromWins = ComputeOdds(wins, 0.05f);
    OddsTable fromP = OddsFromProbabilities(fromWins.probability, 0.05f);
    // A probabilidade em float pode custar um centavo no arredondamento para baixo
    CHECK(fromP.odds.size() == fromWins.odds.size() && fromP.samples == 0 && fromP.wins.empty());
    for (std::size_t i = 0; i < fromP.odds.size() && i < fromWins.odds.size(); ++i)
        CHECK(std::fabs(fromP.odds[i] - fromWins.odds[i]) <= 0.0101f);
    CHECK(fromP.probability == fromWins.probability);

    OddsTable t = OddsFromProbabilities({0.5f, 0.25f, 0.25f}, 0.0f);
    CHECK(Near(t.odds[0], 2.0f) && Near(t.odds[1], 4.0f));
    t = OddsFromProbabilities({0.5f, 0.0f, std::numeric_limits<float>::quiet_NaN()}, 0.0f);
    CHECK(Near(t.probability[1], 0.5f) && Near(t.probability[2], 0.5f) && Near(t.odds[2], 2.0f));
    t = OddsFromProbabilities({0.0f, 0.0f}, 0.0f); // nenhuma positiva: 1/n
    CHECK(Near(t.odds[0], 2.0f));
    t = OddsFromProbabilities({1.0f}, 0.5f);
    CHECK(t.odds[0] == MIN_ODD);
    CHECK(OddsFromProbabilities({}, 0.05f).odds.empty());

    // Histórico com Laplace
    auto h = HistoryProbabilities({2, 0, 1}, 3);
    CHECK(Near(h[0], 3.0f / 6.0f) && Near(h[1], 1.0f / 6.0f) && Near(h[2], 2.0f / 6.0f));
    h = HistoryProbabilities({0, 0}, 0);
    CHECK(Near(h[0], 0.5f) && Near(h[1], 0.5f));
    h = HistoryProbabilities({5, -3}, 2); // races menor que o total de vitórias: usa o total
    CHECK(Near(h[0], 6.0f / 7.0f) && Near(h[1], 1.0f / 7.0f));

    // Mistura normalizada
    auto m = BlendProbabilities({0.6f, 0.4f}, {0.2f, 0.8f}, 0.5f);
    CHECK(Near(m[0], 0.4f) && Near(m[1], 0.6f));
    m = BlendProbabilities({0.6f, 0.4f}, {0.2f, 0.8f}, 2.0f); // limitado a 1
    CHECK(Near(m[0], 0.6f));
    m = BlendProbabilities({1.0f, 1.0f}, {1.0f, 1.0f}, 0.3f); // renormaliza
    CHECK(Near(m[0], 0.5f) && Near(m[1], 0.5f));
    m = BlendProbabilities({0.6f, 0.4f}, {1.0f}, 0.5f); // tamanhos diferentes: devolve a
    CHECK(m.size() == 2 && Near(m[0], 0.6f));
    m = BlendProbabilities({0.6f, 0.4f}, {0.2f, 0.8f}, std::numeric_limits<float>::quiet_NaN());
    CHECK(Near(m[0], 0.6f));
}

} // namespace

int main()
{
    TestRollSpeedFactors();
    TestComputeOdds();
    TestPayout();
    TestWallet();
    TestProbabilityHelpers();
    return TestSummary("BettingTest");
}
