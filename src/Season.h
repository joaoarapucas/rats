#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Betting.h"
#include "Roster.h"

// Temporada curta de corridas (sem OpenGL, testável sem contexto).
//
// Guarda o elenco (compartilhado) e, por jogador, a carteira, a dívida com o
// agiota, os patrocínios e o placar. As regras de cada corrida (bastidores,
// aposta, ordem dos turnos) ficam no Game.

constexpr int MAX_PLAYERS = 6;
constexpr int MAX_PLAYER_NAME = 10;

struct SeasonConfig
{
    int races = 3;
    std::vector<int> betCaps = {75, 150, 0};  // por corrida; 0 = sem teto; falta = último valor
    int startingBalance = 200;
    int ratCount = 6;
    int maxActions = 2;          // ações de capanga por jogador por corrida
    float houseEdge = 0.05f;
    float marketWeight = 0.6f;   // peso da simulação nas odds; o resto é o histórico
    int preseasonRaces = 10;     // corridas simuladas que formam o histórico inicial

    int maxSponsors = 2;         // por jogador
    int sponsorBase = 40;        // custo = base + scale * probabilidade de mercado
    int sponsorScale = 200;
    int sponsorPrize = 100;      // pago a cada patrocinador a cada vitória do patrocinado
    int trainCost = 30;
    float trainGain = 1.04f;     // multiplica a velocidade (permanente)
    float idleDecay = 0.97f;     // patrocinado sem treino na corrida perde velocidade

    float loanRate = 0.15f;      // juros por corrida, compostos
    int loanMax = 1000;
};

struct PlayerAccount
{
    std::string name;
    Wallet wallet;
    int debt = 0;
    std::vector<bool> sponsored;  // por rato
    int biggestWin = 0;
    int biggestLoss = 0;
    int sponsorIncome = 0;
    bool wentBroke = false;

    int Score() const { return wallet.balance - debt; }
    int SponsorCount() const;
};

struct PlayerSettlement
{
    int betPayout = 0;
    int sponsorPrize = 0;
    int interest = 0;
};

struct RaceSettlement
{
    int winner = -1;
    std::vector<PlayerSettlement> players;  // um por jogador
};

class Season
{
public:
    Season() : Season(SeasonConfig{}, 1) {}
    // Sem nomes: um jogador só, chamado "JOGADOR".
    Season(const SeasonConfig& config, std::uint32_t seed, const std::vector<std::string>& playerNames = {});

    const SeasonConfig& GetConfig() const { return config; }
    std::uint32_t GetSeed() const { return seed; }

    // Troca os jogadores (1..MAX_PLAYERS; nomes vazios viram "JOGADOR N").
    // Carteiras, dívidas, patrocínios e placares recomeçam; o elenco fica.
    void SetPlayers(const std::vector<std::string>& names);
    int PlayerCount() const { return static_cast<int>(players.size()); }
    bool IsValidPlayer(int player) const { return player >= 0 && player < PlayerCount(); }
    const PlayerAccount& GetPlayer(int player) const;
    // Índices dos jogadores do maior para o menor placar (empate: ordem de entrada).
    std::vector<int> Ranking() const;

    int RaceNumber() const { return raceIndex + 1; }      // 1-based
    int TotalRaces() const { return config.races; }
    bool IsLastRace() const { return raceIndex + 1 >= config.races; }
    bool IsOver() const { return raceIndex >= config.races; }

    int BetCap() const;               // 0 = sem teto
    int MaxStake(int player) const;   // menor entre saldo e teto

    Wallet& GetWallet(int player);
    const Wallet& GetWallet(int player) const;
    std::vector<RosterRat>& GetRoster() { return roster; }
    const std::vector<RosterRat>& GetRoster() const { return roster; }

    // Histórico inicial: vencedores de corridas simuladas antes da temporada.
    bool PreseasonDone() const { return preseasonDone; }
    void ApplyPreseason(const std::vector<int>& winners);

    // Probabilidades de mercado: mistura da simulação com o histórico público.
    std::vector<float> MarketProbabilities(const std::vector<float>& simulated) const;

    // Patrocínio: cada jogador tem os seus; um rato pode ter vários patrocinadores.
    int SponsorCount(int player) const;
    bool IsSponsored(int rat) const;                 // por algum jogador
    bool IsSponsoredBy(int player, int rat) const;
    int SponsorCost(float marketProbability) const;
    std::string CanSponsor(int player, int rat, int cost) const;
    bool Sponsor(int player, int rat, int cost);

    // Treino: só quem patrocina o rato; uma vez por rato por corrida.
    std::string CanTrain(int player, int rat) const;
    bool Train(int player, int rat);
    bool AnyTrainedThisRace() const;

    // Agiota
    int Debt(int player) const;
    int LoanAmount() const;  // valor de um novo empréstimo
    std::string CanBorrow(int player) const;
    bool Borrow(int player);
    std::string CanRepay(int player) const;
    bool Repay(int player);

    // Fim de uma corrida: registra o vencedor no histórico, paga as apostas e os
    // patrocínios, cobra juros, aplica desgaste e avança para a próxima.
    // `stakes` e `payouts` têm um valor por jogador (faltantes contam como 0).
    RaceSettlement FinishRace(int winner, const std::vector<int>& stakes, const std::vector<int>& payouts);

    // Recarrega a carteira do jogador se zerou (fica marcado como falido).
    bool RefillIfBroke(int player);

    int Score(int player) const;
    void AddSpending(int player, int amount);

private:
    PlayerAccount& Account(int player);

    SeasonConfig config;
    std::uint32_t seed = 1;
    std::vector<RosterRat> roster;
    std::vector<PlayerAccount> players;
    int raceIndex = 0;
    bool preseasonDone = false;
};
