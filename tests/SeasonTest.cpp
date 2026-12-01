// Testes da temporada (teto, patrocínio, treino, agiota, placar, vários jogadores).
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
    CHECK(s.PlayerCount() == 1 && s.GetPlayer(0).name == "JOGADOR");
    CHECK(s.GetWallet(0).balance == 200);
    CHECK(s.BetCap() == 75 && s.MaxStake(0) == 75);
    s.FinishRace(0, {0}, {0});
    CHECK(s.RaceNumber() == 2 && s.BetCap() == 150 && s.MaxStake(0) == 150);
    s.FinishRace(0, {}, {}); // faltantes contam como 0
    CHECK(s.IsLastRace() && s.BetCap() == 0 && s.MaxStake(0) == 200); // sem teto
    s.FinishRace(0, {0}, {0});
    CHECK(s.IsOver());

    // Teto maior que o saldo: limita pelo saldo; lista de tetos curta repete o último
    SeasonConfig cfg;
    cfg.races = 5;
    cfg.betCaps = {50};
    cfg.startingBalance = 30;
    Season t(cfg, 1u);
    CHECK(t.MaxStake(0) == 30);
    for (int i = 0; i < 4; ++i) t.FinishRace(-1, {0}, {0});
    CHECK(t.BetCap() == 50 && t.IsLastRace());

    // Configuração degenerada é corrigida
    SeasonConfig bad;
    bad.races = 0;
    bad.betCaps.clear();
    bad.ratCount = 99;
    Season u(bad, 1u);
    CHECK(u.TotalRaces() == 1 && u.BetCap() == 0 && u.GetRoster().size() == static_cast<std::size_t>(MAX_RATS));
    // Jogador inválido não quebra nada
    CHECK(u.MaxStake(5) == 0 && u.Debt(-1) == 0 && u.CanBorrow(3) == "JOGADOR INVALIDO" && !u.RefillIfBroke(9));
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
    CHECK(s.CanTrain(0, 1) == "SO PATROCINADOS TREINAM");
    CHECK(s.Sponsor(0, 1, 60));
    CHECK(s.GetWallet(0).balance == 140 && s.IsSponsoredBy(0, 1) && s.IsSponsored(1) && s.SponsorCount(0) == 1);
    CHECK(s.CanSponsor(0, 1, 10) == "JA PATROCINADO");
    CHECK(s.CanSponsor(0, 9, 10) == "RATO INVALIDO");
    CHECK(s.CanSponsor(0, 2, 500) == "SALDO INSUFICIENTE");
    CHECK(s.Sponsor(0, 2, 40));
    CHECK(s.CanSponsor(0, 3, 10) == "LIMITE DE PATROCINIOS");

    const float base = s.GetRoster()[1].speedMod;
    CHECK(s.Train(0, 1));
    CHECK(Near(s.GetRoster()[1].speedMod, base * 1.04f) && s.AnyTrainedThisRace());
    CHECK(s.CanTrain(0, 1) == "JA TREINOU NESTA CORRIDA");
    CHECK(s.GetWallet(0).balance == 70);

    // Fim da corrida: patrocinado vence e paga; não treinado desgasta; treino reseta
    RaceSettlement r = s.FinishRace(2, {20}, {0});
    CHECK(r.winner == 2 && r.players.size() == 1);
    CHECK(r.players[0].sponsorPrize == 100 && s.GetPlayer(0).sponsorIncome == 100);
    CHECK(s.GetWallet(0).balance == 170);
    CHECK(Near(s.GetRoster()[2].speedMod, 0.97f));
    CHECK(Near(s.GetRoster()[1].speedMod, base * 1.04f)); // treinou: sem desgaste
    CHECK(!s.AnyTrainedThisRace());
    CHECK(s.GetRoster()[2].wins == 1 && s.GetRoster()[2].races == 1 && s.GetRoster()[0].races == 1);
    CHECK(s.GetPlayer(0).biggestLoss == 20);
}

void TestLoanAndScore()
{
    Season s;
    CHECK(s.CanRepay(0) == "SEM DIVIDA");
    CHECK(s.LoanAmount() == 75);
    CHECK(s.Borrow(0));
    CHECK(s.Debt(0) == 75 && s.GetWallet(0).balance == 275);
    CHECK(s.CanBorrow(0) == "PAGUE A DIVIDA ANTES");
    CHECK(s.Score(0) == 200);

    RaceSettlement r = s.FinishRace(0, {0}, {0});
    CHECK(r.players[0].interest == 12 && s.Debt(0) == 87); // ceil(75 * 1.15) = 87
    r = s.FinishRace(0, {0}, {0});
    CHECK(s.Debt(0) == 101); // ceil(87 * 1.15) = 100.05 -> 101
    CHECK(s.Repay(0));
    CHECK(s.Debt(0) == 0 && s.GetWallet(0).balance == 174);
    // Última corrida sem teto: empréstimo máximo
    CHECK(s.LoanAmount() == 1000);

    // Placar desconta a dívida; maior ganho registrado
    Season t;
    t.Borrow(0);
    t.AddSpending(0, 50);
    t.FinishRace(1, {50}, {250});
    CHECK(t.GetPlayer(0).biggestWin == 200);
    CHECK(t.Score(0) == t.GetWallet(0).balance - t.Debt(0));

    // Falência recarrega e marca
    Season u;
    u.AddSpending(0, 200);
    CHECK(u.RefillIfBroke(0) && u.GetPlayer(0).wentBroke && u.GetWallet(0).balance == 200);
    CHECK(!u.RefillIfBroke(0));
}

void TestMultiplePlayers()
{
    SeasonConfig cfg;
    Season s(cfg, 7u, {"ANA", "", "CAIO"});
    CHECK(s.PlayerCount() == 3);
    CHECK(s.GetPlayer(0).name == "ANA" && s.GetPlayer(1).name == "JOGADOR 2" && s.GetPlayer(2).name == "CAIO");
    for (int p = 0; p < 3; ++p) CHECK(s.GetWallet(p).balance == 200 && s.MaxStake(p) == 75);

    // Carteiras separadas
    s.AddSpending(1, 30);
    CHECK(s.GetWallet(0).balance == 200 && s.GetWallet(1).balance == 170);

    // Patrocínio é por jogador: o mesmo rato pode ter dois patrocinadores, e o
    // limite conta só os do próprio jogador
    CHECK(s.Sponsor(0, 3, 50));
    CHECK(s.CanSponsor(2, 3, 50).empty());
    CHECK(s.Sponsor(2, 3, 50));
    CHECK(s.Sponsor(0, 4, 50));
    CHECK(s.CanSponsor(0, 5, 50) == "LIMITE DE PATROCINIOS");
    CHECK(s.CanSponsor(1, 5, 50).empty());
    CHECK(s.IsSponsored(3) && s.IsSponsoredBy(0, 3) && !s.IsSponsoredBy(1, 3) && s.SponsorCount(2) == 1);
    CHECK(!s.IsSponsored(5));

    // Treino: só quem patrocina; uma vez por rato por corrida, mesmo com dois patrocinadores
    CHECK(s.CanTrain(1, 3) == "SO PATROCINADOS TREINAM");
    const float before = s.GetRoster()[3].speedMod;
    CHECK(s.Train(2, 3));
    CHECK(s.CanTrain(0, 3) == "JA TREINOU NESTA CORRIDA");
    CHECK(Near(s.GetRoster()[3].speedMod, before * 1.04f));
    CHECK(s.GetWallet(2).balance == 200 - 50 - 30);

    // Agiota: dívida de cada um
    CHECK(s.Borrow(1));
    CHECK(s.Debt(1) == 75 && s.Debt(0) == 0 && s.CanBorrow(0).empty());

    // Rato 3 vence: os dois patrocinadores recebem; apostas pagas a cada um
    const int w0 = s.GetWallet(0).balance, w1 = s.GetWallet(1).balance, w2 = s.GetWallet(2).balance;
    RaceSettlement r = s.FinishRace(3, {10, 20, 30}, {50, 0, 0});
    CHECK(r.players.size() == 3);
    CHECK(r.players[0].betPayout == 50 && r.players[0].sponsorPrize == 100 && r.players[0].interest == 0);
    CHECK(r.players[1].betPayout == 0 && r.players[1].sponsorPrize == 0 && r.players[1].interest == 12);
    CHECK(r.players[2].sponsorPrize == 100);
    CHECK(s.GetWallet(0).balance == w0 + 50 + 100);
    CHECK(s.GetWallet(1).balance == w1 && s.Debt(1) == 87);
    CHECK(s.GetWallet(2).balance == w2 + 100);
    CHECK(s.GetPlayer(0).biggestWin == 40 && s.GetPlayer(1).biggestLoss == 20 && s.GetPlayer(2).biggestLoss == 30);
    CHECK(s.GetPlayer(0).sponsorIncome == 100 && s.GetPlayer(1).sponsorIncome == 0);
    // Rato 4 (só da ANA) sem treino desgasta; rato 3 treinou: sem desgaste
    CHECK(Near(s.GetRoster()[4].speedMod, 0.97f) && Near(s.GetRoster()[3].speedMod, before * 1.04f));

    // Ranking pelo placar (saldo - dívida); empate mantém a ordem de entrada
    const std::vector<int> rank = s.Ranking();
    CHECK(rank.size() == 3 && rank[0] == 0);
    CHECK(s.Score(rank[1]) >= s.Score(rank[2]));
    Season tie(cfg, 1u, {"A", "B"});
    CHECK(tie.Ranking() == std::vector<int>({0, 1}));
    tie.AddSpending(0, 1);
    CHECK(tie.Ranking() == std::vector<int>({1, 0}));

    // Falência é por jogador
    s.AddSpending(1, s.GetWallet(1).balance);
    CHECK(s.RefillIfBroke(1) && s.GetPlayer(1).wentBroke && !s.GetPlayer(0).wentBroke);
    CHECK(!s.RefillIfBroke(0));

    // Trocar os jogadores recomeça as contas; o elenco fica
    const float speed0 = s.GetRoster()[0].speed;
    s.SetPlayers({"X"});
    CHECK(s.PlayerCount() == 1 && s.GetWallet(0).balance == 200 && s.Debt(0) == 0 && !s.IsSponsored(3));
    CHECK(s.GetRoster()[0].speed == speed0);
    // Limites: nenhum vira um jogador padrão; mais que MAX_PLAYERS é cortado
    s.SetPlayers({});
    CHECK(s.PlayerCount() == 1 && s.GetPlayer(0).name == "JOGADOR 1");
    s.SetPlayers(std::vector<std::string>(MAX_PLAYERS + 3, "Z"));
    CHECK(s.PlayerCount() == MAX_PLAYERS);
}

} // namespace

int main()
{
    TestCapsAndProgress();
    TestPreseasonAndMarket();
    TestSponsorAndTraining();
    TestLoanAndScore();
    TestMultiplePlayers();
    return TestSummary("SeasonTest");
}
