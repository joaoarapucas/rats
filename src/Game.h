#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Betting.h"
#include "Interventions.h"
#include "Race.h"
#include "RacePlanner.h"
#include "Season.h"
#include "SeedFinder.h"
#include "TileMap.h"

// Fluxo do jogo com aposta numa temporada curta (sem OpenGL, testável sem contexto).
//
//   Preparing -> Backstage -> Betting -> [Resolving] -> Racing -> Result -> Preparing ...
//                                                                       \-> SeasonOver -> Preparing (nova temporada)
//
// Preparing:  aguarda um RacePlan (calculado fora, em background) com os atributos
//             do elenco. Cada pedido de plano tem uma "geração"; planos antigos são
//             ignorados. Ao aceitar, as odds de mercado são travadas e a casa
//             escolhe em segredo os ratos guardados.
// Backstage:  bastidores: ações de capanga, dossiê, patrocínio, treino e agiota.
// Betting:    jogador escolhe rato e valor (limitado pelo teto da corrida).
// Resolving:  se algo nos bastidores mexeu na corrida, uma nova seed é buscada
//             fora (em background) com os atributos modificados.
// Racing:     contagem regressiva e corrida (Race).
// Result:     pagamento de aposta e patrocínio, juros; jornal da corrida.
// SeasonOver: placar final; Confirm começa outra temporada.
//
// Mapas: com um pool (SetMapPool), cada corrida da temporada usa um mapa do pool
// (a primeira num simples, a última num difícil; ver PickSeasonMaps). Sem pool,
// todas as corridas usam o mapa do construtor.

enum class GamePhase { Preparing, Backstage, Betting, Resolving, Racing, Result, SeasonOver };

enum class GameInput {
    SelectPrev,     // item anterior (Backstage) / rato anterior (Betting)
    SelectNext,     // próximo item / próximo rato
    StakeDown,      // rato anterior (Backstage) / -STAKE_STEP (Betting)
    StakeUp,        // próximo rato (Backstage) / +STAKE_STEP (Betting)
    StakeDownFine,  // -1 (Betting)
    StakeUpFine,    // +1 (Betting)
    Confirm,        // executa o item (Backstage) / aposta (Betting) / avança (Result, SeasonOver)
    Back,           // volta da aposta para os bastidores
    SkipCountdown,  // larga já (Racing)
    Replan,         // recalcula o plano (só em Preparing)
};

enum class MenuKind { Action, Sponsor, Train, Loan, ToBetting };

struct MenuEntry
{
    MenuKind kind = MenuKind::ToBetting;
    Action action = Action::Dossier; // só para MenuKind::Action
};

// Itens dos bastidores, na ordem exibida.
const std::vector<MenuEntry>& BackstageMenu();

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
    // O número de ratos do elenco é o de `baseConfig`.
    Game(const RaceConfig& baseConfig, const TileMap& map, const SeasonConfig& seasonConfig, std::uint32_t seasonSeed);
    // Temporada padrão com o saldo inicial dado.
    Game(const RaceConfig& baseConfig, const TileMap& map, int startingBalance);

    // Retorna true se a entrada teve efeito.
    bool Handle(GameInput input);

    // Entrega um plano. Ignorado se não estiver em Preparing, se a geração for
    // antiga ou se o plano foi cancelado. Retorna true se foi aceito.
    bool OnPlanReady(const RacePlan& plan, int generation);

    // Entrega a seed da corrida modificada (Resolving). Mesma regra de gerações.
    bool OnRaceResolved(const SeedSearchResult& result, int generation);

    // Troca o mapa da corrida atual (recarga, modo debug). Recusado durante a
    // corrida. Desfaz a rodada em andamento (bastidores e aposta) e pede um novo
    // plano. As próximas corridas seguem a ordem da temporada.
    bool SetMap(const TileMap& map);

    // Mapas disponíveis para o rodízio (devem ser válidos para a configuração
    // base). Sorteia a ordem da temporada atual e, fora da corrida, já troca o
    // mapa da corrida atual. Pool vazio volta ao mapa fixo.
    void SetMapPool(const std::vector<TileMap>& pool);
    // Índices no pool dos mapas de cada corrida da temporada (vazio sem pool).
    const std::vector<int>& GetSeasonMaps() const { return seasonMaps; }
    // Muda sempre que o mapa exibido muda (para o main refazer as malhas).
    int GetMapVersion() const { return mapVersion; }

    // Interrompe a corrida em andamento ou a busca de seed (modo debug), desfaz a
    // rodada (aposta e bastidores) e pede um novo plano. False se não havia corrida.
    bool AbortRace();

    // Faixa de duração das corridas (usada para programar o sonífero).
    void SetDurationWindow(const DurationWindow& window) { durationWindow = window; }

    void Update(float deltaTime);

    GamePhase GetPhase() const { return phase; }
    int GetPlanGeneration() const { return planGeneration; }
    int GetResolveGeneration() const { return resolveGeneration; }
    const RaceConfig& GetBaseConfig() const { return baseConfig; }
    // Configuração para o planejamento: base + atributos do elenco atual.
    RaceConfig GetPlanConfig() const;
    // Configuração da corrida modificada pelos bastidores (válida em Resolving).
    const RaceConfig& GetResolveConfig() const { return resolveConfig; }
    std::uint32_t GetResolveSeed() const { return plan ? plan->raceSeed : 0u; }
    const TileMap& GetMap() const { return map; }
    const Season& GetSeason() const { return season; }
    const Wallet& GetWallet() const { return season.GetWallet(); }
    const Backstage& GetBackstage() const { return backstage; }
    int GetSelected() const { return selected; }
    int GetMenuRow() const { return menuRow; }
    int GetStake() const { return stake; }
    const std::string& GetMessage() const { return message; }
    const RacePlan* GetPlan() const { return plan ? &*plan : nullptr; }
    const Race* GetRace() const { return race ? &*race : nullptr; }
    const BetRecord& GetBet() const { return bet; }  // aposta atual (Racing) ou última (Result)
    const RaceSettlement& GetSettlement() const { return settlement; }
    const std::vector<std::string>& GetNews() const { return news; }
    // Probabilidade de mercado (a usada nas odds travadas) de cada rato.
    const std::vector<float>& GetMarketProbability() const { return marketProbability; }
    int SponsorCost(int rat) const;
    // Motivo pelo qual o item do menu não pode ser usado agora para o rato selecionado.
    std::string MenuBlockReason(int row) const;
    int MenuCost(int row) const; // custo do item para o rato selecionado (0 se não se aplica)
    bool WasRefilled() const { return refilled; }    // saldo recarregado ao abrir a rodada
    // true se a corrida exibida terminou diferente da pré-simulada (bug de determinismo)
    bool PredictionMismatch() const { return mismatch; }

private:
    void RequestPlan();
    void ClampStake();
    void CancelRound();
    void StartRace(const RaceConfig& config, bool valid, int winner, float duration);
    bool HandleBackstage(GameInput input);
    void PickSeasonMapOrder();
    void ApplyRaceMap();
    void ChangeMap(const TileMap& newMap);
    bool RunMenuItem();
    void BuildNews();

    RaceConfig baseConfig;
    TileMap map;
    SeasonConfig seasonConfig;
    std::uint32_t seasonSeed = 1;
    Season season;
    std::optional<Season> roundStart;
    std::vector<TileMap> mapPool;
    std::vector<int> seasonMaps;
    int mapVersion = 0; // estado ao abrir a rodada, para desfazer
    DurationWindow durationWindow;

    GamePhase phase = GamePhase::Preparing;
    int planGeneration = 0;
    int resolveGeneration = 0;
    std::optional<RacePlan> plan;
    std::optional<Race> race;
    Backstage backstage;
    RaceConfig resolveConfig;
    std::vector<float> marketProbability;

    int selected = 0;
    int menuRow = 0;
    int stake = DEFAULT_STAKE;
    std::string message;
    BetRecord bet;
    RaceSettlement settlement;
    std::vector<std::string> news;
    bool refilled = false;
    bool mismatch = false;
    bool predictionValid = false;
    int predictedWinner = -1;
    float predictedDuration = 0.0f;
};
