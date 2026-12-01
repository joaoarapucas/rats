#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "Race.h"
#include "Roster.h"
#include "TileMap.h"

// Bastidores: ações pagas antes da aposta (sem OpenGL, testável sem contexto).
//
// As odds já estão travadas quando o jogador age: nada aqui muda as odds, só a
// corrida que vai ser disputada. A casa guarda alguns ratos em segredo; mexer
// num rato guardado é bloqueado e multado.

enum class Action : int {
    Dossier,    // revela atributos e guarda do rato; não conta no limite de ações
    Steroids,   // anabolizante: + velocidade nesta corrida
    Fatten,     // engordar: + tamanho nesta corrida
    Shrink,     // encolher: - tamanho nesta corrida
    BadCheese,  // queijo estragado: ruído de colisão alto nesta corrida
    Trip,       // rasteira: - velocidade pelo resto da temporada
    Trap,       // ratoeira: armadilhas que só pegam o alvo; a guarda não bloqueia
    Sleeper,    // sonífero: chance de cochilar no meio da corrida
};
constexpr int ACTION_COUNT = 8;

struct ActionInfo
{
    Action action;
    const char* name;        // em maiúsculas, sem acento (fonte do HUD)
    const char* effect;      // descrição curta para o painel
    int cost;
    bool countsAsAction;     // consome uma das ações da corrida
    bool guardable;          // a guarda da casa bloqueia
    bool reported;           // sai no jornal quando dá certo
    int fineMultiplier;      // multa = custo * multiplicador, se bloqueada
    bool forbiddenLastRace;
};

const ActionInfo& GetActionInfo(Action action);

// Parâmetros dos efeitos (ajustáveis pelo balanceamento).
constexpr float STEROIDS_SPEED = 1.18f;
constexpr float FATTEN_SIZE = 1.40f;   // engordar: maior e mais lento
constexpr float FATTEN_SPEED = 0.90f;
constexpr float SHRINK_SIZE = 0.70f;   // encolher: menor e mais ágil
constexpr float SHRINK_SPEED = 1.06f;
constexpr float BAD_CHEESE_NOISE_DEG = 30.0f; // queijo podre: sem rumo, sem faro e mais lento
constexpr float BAD_CHEESE_SPEED = 0.93f;
constexpr float TRIP_SPEED = 0.92f;
constexpr int TRAPS_PER_PURCHASE = 2;
constexpr float TRAP_STUN = 2.0f;
constexpr float TRAP_SIZE_TILES = 2.0f;
constexpr int TRAP_MIN_STEPS = 1;      // distância (em células) da chegada
constexpr int TRAP_MAX_STEPS = 4;
constexpr float SLEEPER_CHANCE = 0.5f;
constexpr float SLEEPER_DURATION = 4.0f;

struct PurchaseResult
{
    bool accepted = false;  // a ação foi paga (mesmo se bloqueada)
    bool blocked = false;   // a guarda da casa barrou
    int cost = 0;
    int fine = 0;
    std::string message;    // retorno imediato ao jogador
};

// Efeitos de uma corrida, por rato.
struct RaceEffects
{
    std::vector<float> speedMul;
    std::vector<float> sizeMul;
    std::vector<bool> badCheese;
    std::vector<bool> sleeper;      // sonífero vai fazer efeito
    std::vector<float> sleeperAt;   // fração da duração mínima da corrida em que cochila
    std::vector<int> traps;         // ratoeiras compradas por rato

    explicit RaceEffects(int ratCount = 0);
};

// Junta os efeitos de vários jogadores na mesma corrida: multiplicadores se
// multiplicam, ratoeiras se somam, queijo podre vale se alguém deu; o sonífero
// faz efeito se algum deu certo (no momento do primeiro que deu certo).
RaceEffects CombineEffects(const std::vector<RaceEffects>& all, int ratCount);

// Ações do jogador numa corrida.
class Backstage
{
public:
    Backstage() = default;
    // `houseGuards`: um valor por rato. `seed` decide o sorteio do sonífero.
    Backstage(std::vector<bool> houseGuards, std::uint32_t seed, bool lastRace, int maxActions);

    // Motivo pelo qual a ação não pode ser comprada agora (vazio = pode).
    std::string CanBuy(Action action, int target, int balance) const;

    // Compra a ação. O chamador desconta cost + fine do saldo. A rasteira, se não
    // for bloqueada, altera `roster` na hora (efeito permanente).
    PurchaseResult Buy(Action action, int target, int balance, std::vector<RosterRat>& roster);

    int RatCount() const { return static_cast<int>(houseGuards.size()); }
    int ActionsUsed() const { return actionsUsed; }
    int MaxActions() const { return maxActions; }
    bool Done(Action action, int target) const;
    bool Revealed(int rat) const;        // dossiê comprado
    bool KnownGuarded(int rat) const;    // jogador sabe que está guardado (dossiê ou flagra)
    bool IsHouseGuarded(int rat) const;
    bool AnyEffect() const { return anyEffect; } // alguma ação não bloqueada que mexe na corrida
    int Spent() const { return spent; }
    int Fines() const { return fines; }
    const RaceEffects& Effects() const { return effects; }
    // Ações que deram certo e saem no jornal ("ANABOLIZANTE EM AZUL").
    const std::vector<std::string>& News() const { return news; }

private:
    std::vector<bool> houseGuards;
    std::vector<bool> revealed;
    std::vector<bool> caught;
    std::vector<std::vector<bool>> done; // [ação][rato]
    RaceEffects effects;
    std::vector<std::string> news;
    std::mt19937 rng;
    bool lastRace = false;
    int maxActions = 2;
    int actionsUsed = 0;
    int spent = 0;
    int fines = 0;
    bool anyEffect = false;
};

// Sorteia os ratos guardados pela casa: 1 ou 2, com chance proporcional à
// probabilidade de vitória (favoritos são mais guardados). Um valor por rato.
std::vector<bool> PickHouseGuards(const std::vector<float>& probability, std::mt19937& rng);

// Centros de `count` células livres distintas para ratoeiras, de preferência a
// TRAP_MIN_STEPS..TRAP_MAX_STEPS passos do objetivo (busca em largura com o
// portão aberto), onde todo rato precisa passar. Menos se o mapa não tiver
// células livres suficientes.
std::vector<glm::vec2> PickTrapPositions(const TileMap& map, int count, std::mt19937& rng);

// Aplica os efeitos da corrida sobre a configuração do elenco. `minDuration` é a
// duração mínima esperada da corrida (o sonífero cochila numa fração dela).
// Tamanhos são reajustados ao mapa (FitSizesToMap).
RaceConfig ApplyEffects(const RaceConfig& rosterConfig, const RaceEffects& effects, const TileMap& map,
                        std::uint32_t seed, float minDuration);
