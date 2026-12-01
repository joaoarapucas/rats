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

// Fluxo do jogo com aposta numa temporada curta, para 1 a MAX_PLAYERS jogadores
// revezando o mesmo teclado (sem OpenGL, testável sem contexto).
//
//   Lobby -> Preparing -> { [Handoff] -> Backstage <-> Betting } x jogadores -> [Resolving] -> Racing -> Result
//   Result -> Preparing (próxima corrida) ou SeasonOver -> Lobby (nova temporada, mesmos nomes)
//
// Lobby:      cada jogador digita o nome e confirma; ENTER com o nome vazio começa
//             a temporada. O plano da 1a corrida já é calculado enquanto isso.
// Preparing:  aguarda um RacePlan (calculado fora, em background) com os atributos
//             do elenco. Cada pedido de plano tem uma "geração"; planos antigos são
//             ignorados. Ao aceitar, as odds de mercado são travadas e a casa
//             escolhe em segredo os ratos guardados (os mesmos para todos).
// Handoff:    só com 2+ jogadores: "vez de FULANO", para passar o teclado.
// Backstage:  bastidores do jogador da vez: capanga, dossiê, patrocínio, treino e
//             agiota. Cada jogador tem as próprias ações, dossiês e flagras.
// Betting:    o jogador da vez escolhe rato e valor (limitado pelo teto da corrida).
//             Confirmar passa a vez; depois do último, a corrida começa.
// Resolving:  se algo nos bastidores (de qualquer jogador) mexeu na corrida, uma
//             nova seed é buscada fora (em background) com os efeitos somados.
// Racing:     contagem regressiva e corrida (Race).
// Result:     pagamento de apostas e patrocínios, juros; jornal da corrida.
// SeasonOver: placar final (ranking); Confirm volta ao Lobby.
//
// A ordem dos turnos gira a cada corrida: na corrida N começa o jogador
// (N - 1) % jogadores.
//
// Mapas: com um pool (SetMapPool), cada corrida da temporada usa um mapa do pool
// (a primeira num simples, a última num difícil; ver PickSeasonMaps). Sem pool,
// todas as corridas usam o mapa do construtor.

enum class GamePhase { Lobby, Preparing, Handoff, Backstage, Betting, Resolving, Racing, Result, SeasonOver };

enum class GameInput {
    SelectPrev,     // item anterior (Backstage) / rato anterior (Betting)
    SelectNext,     // próximo item / próximo rato
    StakeDown,      // rato anterior (Backstage) / -STAKE_STEP (Betting)
    StakeUp,        // próximo rato (Backstage) / +STAKE_STEP (Betting)
    StakeDownFine,  // -1 (Betting)
    StakeUpFine,    // +1 (Betting)
    Confirm,        // adiciona nome / começa (Lobby), passa a vez (Handoff), executa o item
                    // (Backstage), aposta (Betting), avança (Result, SeasonOver)
    Back,           // volta da aposta para os bastidores
    Erase,          // apaga letra ou último nome (Lobby); no resto, igual a Back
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

// Caractere do nome de jogador para um codepoint Unicode digitado: letras viram
// maiúsculas (acentos do português perdem o acento), dígitos, espaço, '-' e '.'
// passam; o resto vira 0 (ignorado).
char PlayerNameChar(unsigned int codepoint);
// Nome limpo: só caracteres aceitos por PlayerNameChar (ASCII), sem espaços nas
// pontas ou repetidos, com no máximo MAX_PLAYER_NAME caracteres.
std::string CleanPlayerName(const std::string& name);

struct BetRecord
{
    int rat = -1;
    int stake = 0;
    float odd = 0.0f;
    int winner = -1;
    int payout = 0; // 0 se perdeu
    bool placed = false;
};

class Game
{
public:
    static constexpr int STAKE_STEP = 5;
    static constexpr int DEFAULT_STAKE = 10;

    // `baseConfig` e `map` devem ser válidos entre si (RaceConfig::Validate).
    // O número de ratos do elenco é o de `baseConfig`. Começa no Lobby.
    Game(const RaceConfig& baseConfig, const TileMap& map, const SeasonConfig& seasonConfig, std::uint32_t seasonSeed);
    // Temporada padrão com o saldo inicial dado.
    Game(const RaceConfig& baseConfig, const TileMap& map, int startingBalance);

    // Retorna true se a entrada teve efeito.
    bool Handle(GameInput input);

    // Lobby: acrescenta um caractere (codepoint Unicode) ao nome sendo digitado.
    bool TypeChar(unsigned int codepoint);
    // Lobby: começa a temporada com esses jogadores (1..MAX_PLAYERS nomes não
    // vazios depois de CleanPlayerName). Retorna false fora do Lobby ou se a
    // lista for inválida. É o que ENTER com o nome vazio faz.
    bool StartSeason(const std::vector<std::string>& names);

    // Entrega um plano. No Lobby fica guardado até a temporada começar. Ignorado
    // em outras fases que não Preparing, se a geração for antiga ou se o plano
    // foi cancelado. Retorna true se foi aceito (ou guardado).
    bool OnPlanReady(const RacePlan& plan, int generation);
    // true se o main deve calcular um plano (geração GetPlanGeneration()).
    bool WantsPlan() const { return phase == GamePhase::Preparing || (phase == GamePhase::Lobby && !pendingPlan); }

    // Entrega a seed da corrida modificada (Resolving). Mesma regra de gerações.
    bool OnRaceResolved(const SeedSearchResult& result, int generation);

    // Troca o mapa da corrida atual (recarga, modo debug). Recusado durante a
    // corrida. Desfaz a rodada em andamento (bastidores e apostas de todos) e
    // pede um novo plano. As próximas corridas seguem a ordem da temporada.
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
    // rodada (apostas e bastidores) e pede um novo plano. False se não havia corrida.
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

    // Lobby
    const std::vector<std::string>& GetLobbyNames() const { return lobbyNames; }
    const std::string& GetNameDraft() const { return nameDraft; }

    // Jogadores. "Da vez" é quem está agindo (Handoff, Backstage, Betting); depois
    // da última aposta continua sendo o último a apostar.
    int PlayerCount() const { return season.PlayerCount(); }
    int GetCurrentPlayer() const;
    int GetTurnIndex() const { return turnIndex; } // posição do jogador da vez nesta corrida (0-based)
    const std::string& GetPlayerName(int player) const { return season.GetPlayer(player).name; }
    const Wallet& GetWallet() const { return season.GetWallet(GetCurrentPlayer()); }
    const Backstage& GetBackstage() const;          // do jogador da vez
    const BetRecord& GetBet() const;                // do jogador da vez
    const std::vector<BetRecord>& GetBets() const { return bets; } // um por jogador
    bool WasRefilled() const;                       // saldo do jogador da vez recarregado ao abrir a rodada

    int GetSelected() const { return selected; }
    int GetMenuRow() const { return menuRow; }
    int GetStake() const { return stake; }
    const std::string& GetMessage() const { return message; }
    const RacePlan* GetPlan() const { return plan ? &*plan : nullptr; }
    const Race* GetRace() const { return race ? &*race : nullptr; }
    const RaceSettlement& GetSettlement() const { return settlement; }
    const std::vector<std::string>& GetNews() const { return news; }
    // Probabilidade de mercado (a usada nas odds travadas) de cada rato.
    const std::vector<float>& GetMarketProbability() const { return marketProbability; }
    int SponsorCost(int rat) const;
    // Motivo pelo qual o item do menu não pode ser usado agora para o rato selecionado.
    std::string MenuBlockReason(int row) const;
    int MenuCost(int row) const; // custo do item para o rato selecionado (0 se não se aplica)
    // true se a corrida exibida terminou diferente da pré-simulada (bug de determinismo)
    bool PredictionMismatch() const { return mismatch; }

private:
    struct TurnMemory
    {
        int rat = 0;
        int stake = DEFAULT_STAKE;
    };

    void RequestPlan();
    void AcceptPlan(const RacePlan& newPlan);
    bool ValidPlan(const RacePlan& candidate, int generation) const;
    void BeginTurn();
    void ClampStake();
    void CancelRound();
    void LaunchRace();
    void StartRace(const RaceConfig& config, bool valid, int winner, float duration);
    bool HandleLobby(GameInput input);
    bool HandleBackstage(GameInput input);
    bool HandleBetting(GameInput input);
    void PickSeasonMapOrder();
    void ApplyRaceMap();
    void ChangeMap(const TileMap& newMap);
    bool RunMenuItem();
    void BuildNews();
    bool AnyBackstageEffect() const;

    RaceConfig baseConfig;
    TileMap map;
    SeasonConfig seasonConfig;
    std::uint32_t seasonSeed = 1;
    Season season;
    std::optional<Season> roundStart; // estado ao abrir a rodada, para desfazer
    std::vector<TileMap> mapPool;
    std::vector<int> seasonMaps;
    int mapVersion = 0;
    DurationWindow durationWindow;

    GamePhase phase = GamePhase::Lobby;
    std::vector<std::string> lobbyNames;
    std::string nameDraft;
    int planGeneration = 0;
    int resolveGeneration = 0;
    std::optional<RacePlan> plan;
    std::optional<RacePlan> pendingPlan; // chegou durante o Lobby
    std::optional<Race> race;
    std::vector<Backstage> backstages;   // um por jogador
    RaceConfig resolveConfig;
    std::vector<float> marketProbability;

    int firstPlayer = 0;
    int turnIndex = 0;
    std::vector<TurnMemory> memory;      // um por jogador
    std::vector<BetRecord> bets;         // um por jogador
    std::vector<bool> refilled;          // um por jogador

    int selected = 0;
    int menuRow = 0;
    int stake = DEFAULT_STAKE;
    std::string message;
    RaceSettlement settlement;
    std::vector<std::string> news;
    bool mismatch = false;
    bool predictionValid = false;
    int predictedWinner = -1;
    float predictedDuration = 0.0f;
};
