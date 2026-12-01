// Testes da temporada (teto, patrocínio, treino, agiota, placar).
#include <cmath>
#include <cstdio>

#include "Season.h"
#include "TestCheck.h"

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

void TestCapsAndProgress()
{
    Season s;
    CHECK(s.TotalRaces() == 3 && s.RaceNumber() == 1 && !s.IsLastRace() && !s.IsOver());
    CHECK(s.GetWallet().balance == 200);
    CHECK(s.BetCap() == 75 && s.MaxStake() == 75);
    s.FinishRace(0, 0, 0);
    CHECK(s.RaceNumber() == 2 && s.BetCap() == 150 && s.MaxStake() == 150);
    s.FinishRace(0, 0, 0);
    CHECK(s.IsLastRace() && s.BetCap() == 0 && s.MaxStake() == 200); // sem teto
    s.FinishRace(0, 0, 0);
    CHECK(s.IsOver());

    // Teto maior que o saldo: limita pelo saldo; lista de tetos curta repete o último
    SeasonConfig cfg;
    cfg.races = 5;
    cfg.betCaps = {50};
    cfg.startingBalance = 30;
    Season t(cfg, 1u);
    CHECK(t.MaxStake() == 30);
    for (int i = 0; i < 4; ++i) t.FinishRace(-1, 0, 0);
    CHECK(t.BetCap() == 50 && t.IsLastRace());

    // Configuração degenerada é corrigida
    SeasonConfig bad;
    bad.races = 0;
    bad.betCaps.clear();
    bad.ratCount = 99;
    Season u(bad, 1u);
    CHECK(u.TotalRaces() == 1 && u.BetCap() == 0 && u.GetRoster().size() == static_cast<std::size_t>(MAX_RATS));
}

void TestPreseasonAndMarket()
{
    Season s;
    CHECK(!s.PreseasonDone());
    s.ApplyPreseason({0, 0, 0, 1, 2, 0, 0, 1, 5, 0});
    CHECK(s.PreseasonDone());
    CHECK(s.GetRoster()[0].wins == 6 && s.GetRoster()[1].wins == 2 && s.GetRoster()[4].wins == 0);
    CHECK(s.GetRoster()[4].races == 10);
    s.ApplyPreseason({4, 4, 4}); // só a primeira vale
    CHECK(s.GetRoster()[4].wins == 0);

    // Mercado: 60% simulação + 40% histórico
    const std::vector<float> sim(6, 1.0f / 6.0f);
    auto market = s.MarketProbabilities(sim);
    CHECK(market.size() == 6);
    float sum = 0.0f;
    for (float p : market) sum += p;
    CHECK(Near(sum, 1.0f));
    CHECK(market[0] > market[1] && market[1] > market[4]);
    const float hist0 = 7.0f / 16.0f; // (6 + 1) / (10 + 6)
    CHECK(Near(market[0], 0.6f / 6.0f + 0.4f * hist0, 1e-3f));
}

void TestSponsorAndTraining()
{
    Season s;
    CHECK(s.SponsorCost(0.0f) == 40 && s.SponsorCost(0.5f) == 140 && s.SponsorCost(0.123f) == 65);
    CHECK(s.SponsorCost(std::nanf("")) == 40);
    CHECK(s.CanTrain(1) == "SO PATROCINADOS TREINAM");
    CHECK(s.Sponsor(1, 60));
    CHECK(s.GetWallet().balance == 140 && s.GetRoster()[1].sponsored && s.SponsorCount() == 1);
    CHECK(s.CanSponsor(1, 10) == "JA PATROCINADO");
    CHECK(s.CanSponsor(9, 10) == "RATO INVALIDO");
    CHECK(s.CanSponsor(2, 500) == "SALDO INSUFICIENTE");
    CHECK(s.Sponsor(2, 40));
    CHECK(s.CanSponsor(3, 10) == "LIMITE DE PATROCINIOS");

    const float base = s.GetRoster()[1].speedMod;
    CHECK(s.Train(1));
    CHECK(Near(s.GetRoster()[1].speedMod, base * 1.04f) && s.AnyTrainedThisRace());
    CHECK(s.CanTrain(1) == "JA TREINOU NESTA CORRIDA");
    CHECK(s.GetWallet().balance == 70);

    // Fim da corrida: patrocinado vence e paga; não treinado desgasta; treino reseta
    RaceSettlement r = s.FinishRace(2, 20, 0);
    CHECK(r.sponsorPrize == 100 && s.SponsorIncome() == 100);
    CHECK(s.GetWallet().balance == 170);
    CHECK(Near(s.GetRoster()[2].speedMod, 0.97f));
    CHECK(Near(s.GetRoster()[1].speedMod, base * 1.04f)); // treinou: sem desgaste
    CHECK(!s.AnyTrainedThisRace());
    CHECK(s.GetRoster()[2].wins == 1 && s.GetRoster()[2].races == 1 && s.GetRoster()[0].races == 1);
    CHECK(s.BiggestLoss() == 20);
}

void TestLoanAndScore()
{
    Season s;
    CHECK(s.CanRepay() == "SEM DIVIDA");
    CHECK(s.LoanAmount() == 75);
    CHECK(s.Borrow());
    CHECK(s.Debt() == 75 && s.GetWallet().balance == 275);
    CHECK(s.CanBorrow() == "PAGUE A DIVIDA ANTES");
    CHECK(s.Score() == 200);

    RaceSettlement r = s.FinishRace(0, 0, 0);
    CHECK(r.interest == 12 && s.Debt() == 87); // ceil(75 * 1.15) = 87
    r = s.FinishRace(0, 0, 0);
    CHECK(s.Debt() == 101); // ceil(87 * 1.15) = 100.05 -> 101
    CHECK(s.Repay());
    CHECK(s.Debt() == 0 && s.GetWallet().balance == 174);
    // Última corrida sem teto: empréstimo máximo
    CHECK(s.LoanAmount() == 1000);

    // Placar desconta a dívida; maior ganho registrado
    Season t;
    t.Borrow();
    t.AddSpending(50);
    t.FinishRace(1, 50, 250);
    CHECK(t.BiggestWin() == 200);
    CHECK(t.Score() == t.GetWallet().balance - t.Debt());

    // Falência recarrega e marca
    Season u;
    u.AddSpending(200);
    CHECK(u.RefillIfBroke() && u.WentBroke() && u.GetWallet().balance == 200);
    CHECK(!u.RefillIfBroke());
}

} // namespace

int main()
{
    TestCapsAndProgress();
    TestPreseasonAndMarket();
    TestSponsorAndTraining();
    TestLoanAndScore();
    return TestSummary("SeasonTest");
}
