#pragma once

#include <optional>

#include "Betting.h"
#include "Race.h"
#include "RacePlanner.h"
#include "TileMap.h"

// Fluxo do jogo com aposta (sem OpenGL, testável sem contexto).
//
//   Preparing -> Betting -> Racing -> Result -> Preparing ...
//
// Preparing: aguarda um RacePlan (calculado fora, em background). Cada pedido de
//            plano tem uma "geração"; planos de gerações antigas são ignorados.
// Betting:   jogador escolhe rato e valor; a corrida já existe (ratos no spawn,
//            contagem parada) para o mapa aparecer como vai largar.
// Racing:    contagem regressiva e corrida (Race).
// Result:    pagamento feito; Confirm ou Replan pede a próxima corrida.

enum class GamePhase { Preparing, Betting, Racing, Result };

enum class GameInput {
    SelectPrev,     // rato anterior
    SelectNext,     // próximo rato
    StakeDown,      // -STAKE_STEP
    StakeUp,        // +STAKE_STEP
    StakeDownFine,  // -1
    StakeUpFine,    // +1
    Confirm,        // aposta (Betting) / próxima corrida (Result)
    SkipCountdown,  // larga já (Racing)
    Replan,         // novos stats e odds (Preparing, Betting, Result)
};

struct BetRecord
{
    int rat = -1;
    int stake = 0;
    float odd = 0.0f;
    int winner = -1;
    int payout = 0; // 0 se perdeu
};

class Game
{
public:
    static constexpr int STAKE_STEP = 5;
    static constexpr int DEFAULT_STAKE = 10;

    // `baseConfig` e `map` devem ser válidos entre si (RaceConfig::Validate).
    Game(const RaceConfig& baseConfig, const TileMap& map, int startingBalance);

    // Retorna true se a entrada teve efeito.
    bool Handle(GameInput input);

    // Entrega um plano. Ignorado se não estiver em Preparing, se a geração for
    // antiga ou se o plano foi cancelado. Retorna true se foi aceito.
    bool OnPlanReady(const RacePlan& plan, int generation);

    // Troca o mapa (recarga). Recusado durante a corrida. Pede um novo plano.
    bool SetMap(const TileMap& map);

    // Interrompe a corrida em andamento (modo debug), devolve a aposta e pede um
    // novo plano. Retorna false se não havia corrida.
    bool AbortRace();

    void Update(float deltaTime);

    GamePhase GetPhase() const { return phase; }
    int GetPlanGeneration() const { return planGeneration; }
    const RaceConfig& GetBaseConfig() const { return baseConfig; }
    const TileMap& GetMap() const { return map; }
    const Wallet& GetWallet() const { return wallet; }
    int GetSelected() const { return selected; }
    int GetStake() const { return stake; }
    const RacePlan* GetPlan() const { return plan ? &*plan : nullptr; }
    const Race* GetRace() const { return race ? &*race : nullptr; }
    const BetRecord& GetBet() const { return bet; }  // aposta atual (Racing) ou última (Result)
    bool WasRefilled() const { return refilled; }    // saldo recarregado ao entrar em Betting
    // true se a corrida exibida terminou diferente da pré-simulada (bug de determinismo)
    bool PredictionMismatch() const { return mismatch; }

private:
    void RequestPlan();
    void ClampStake();

    RaceConfig baseConfig;
    TileMap map;
    Wallet wallet;

    GamePhase phase = GamePhase::Preparing;
    int planGeneration = 0;
    std::optional<RacePlan> plan;
    std::optional<Race> race;

    int selected = 0;
    int stake = DEFAULT_STAKE;
    BetRecord bet;
    bool refilled = false;
    bool mismatch = false;
};
