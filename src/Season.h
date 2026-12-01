#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Betting.h"
#include "Roster.h"

// Temporada curta de corridas (sem OpenGL, testável sem contexto).
//
// Guarda o elenco, a carteira, a dívida com o agiota, o teto de aposta e o
// placar. As regras de cada corrida (bastidores, aposta) ficam no Game.

struct SeasonConfig
{
    int races = 3;
    std::vector<int> betCaps = {75, 150, 0};  // por corrida; 0 = sem teto; falta = último valor
    int startingBalance = 200;
    int ratCount = 6;
    int maxActions = 2;          // ações de capanga por corrida
    float houseEdge = 0.05f;
    float marketWeight = 0.6f;   // peso da simulação nas odds; o resto é o histórico
    int preseasonRaces = 10;     // corridas simuladas que formam o histórico inicial

    int maxSponsors = 2;
    int sponsorBase = 40;        // custo = base + scale * probabilidade de mercado
    int sponsorScale = 200;
    int sponsorPrize = 100;      // pago a cada vitória do patrocinado
    int trainCost = 30;
    float trainGain = 1.04f;     // multiplica a velocidade (permanente)
    float idleDecay = 0.97f;     // patrocinado sem treino na corrida perde velocidade

    float loanRate = 0.15f;      // juros por corrida, compostos
    int loanMax = 1000;
};

struct RaceSettlement
{
    int winner = -1;
    int betPayout = 0;
    int sponsorPrize = 0;
    int interest = 0;
};

class Season
{
public:
    Season() : Season(SeasonConfig{}, 1) {}
    Season(const SeasonConfig& config, std::uint32_t seed);

    const SeasonConfig& GetConfig() const { return config; }
    std::uint32_t GetSeed() const { return seed; }

    int RaceNumber() const { return raceIndex + 1; }      // 1-based
    int TotalRaces() const { return config.races; }
    bool IsLastRace() const { return raceIndex + 1 >= config.races; }
    bool IsOver() const { return raceIndex >= config.races; }

    int BetCap() const;    // 0 = sem teto
    int MaxStake() const;  // menor entre saldo e teto

    Wallet& GetWallet() { return wallet; }
    const Wallet& GetWallet() const { return wallet; }
    std::vector<RosterRat>& GetRoster() { return roster; }
    const std::vector<RosterRat>& GetRoster() const { return roster; }

    // Histórico inicial: vencedores de corridas simuladas antes da temporada.
    bool PreseasonDone() const { return preseasonDone; }
    void ApplyPreseason(const std::vector<int>& winners);

    // Probabilidades de mercado: mistura da simulação com o histórico público.
    std::vector<float> MarketProbabilities(const std::vector<float>& simulated) const;

    // Patrocínio
    int SponsorCount() const;
    int SponsorCost(float marketProbability) const;
    std::string CanSponsor(int rat, int cost) const;
    bool Sponsor(int rat, int cost);

    // Treino (só patrocinados, uma vez por corrida)
    std::string CanTrain(int rat) const;
    bool Train(int rat);
    bool AnyTrainedThisRace() const;

    // Agiota
    int Debt() const { return debt; }
    int LoanAmount() const;  // valor de um novo empréstimo
    std::string CanBorrow() const;
    bool Borrow();
    std::string CanRepay() const;
    bool Repay();

    // Fim de uma corrida: registra o vencedor no histórico, paga aposta e
    // patrocínio, cobra juros, aplica desgaste e avança para a próxima.
    RaceSettlement FinishRace(int winner, int stake, int betPayout);

    // Recarrega a carteira se zerou (a temporada fica marcada como falida).
    bool RefillIfBroke();

    int Score() const { return wallet.balance - debt; }
    int BiggestWin() const { return biggestWin; }
    int BiggestLoss() const { return biggestLoss; }
    int SponsorIncome() const { return sponsorIncome; }
    bool WentBroke() const { return wentBroke; }
    void AddSpending(int amount) { wallet.balance -= amount; }

private:
    SeasonConfig config;
    std::uint32_t seed = 1;
    std::vector<RosterRat> roster;
    Wallet wallet;
    int raceIndex = 0;
    bool preseasonDone = false;
    int debt = 0;
    int biggestWin = 0;
    int biggestLoss = 0;
    int sponsorIncome = 0;
    bool wentBroke = false;
};
