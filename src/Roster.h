#pragma once

#include <cstdint>
#include <vector>

#include "Race.h"
#include "TileMap.h"

// Elenco da temporada (sem OpenGL, testável sem contexto).
//
// Cada rato tem identidade fixa (a cor do índice) e atributos sorteados no
// início da temporada. Os atributos viram parâmetros da física da corrida:
//   VEL (speed)  -> fator de velocidade
//   TAM (size)   -> fator de tamanho (limitado pelo que o mapa comporta)
//   DES (clumsy) -> ruído angular por colisão
//   FAR (nose)   -> giro em direção ao objetivo a cada colisão

constexpr float ROSTER_SPEED_MIN = 0.82f;
constexpr float ROSTER_SPEED_MAX = 1.18f;
constexpr float ROSTER_SIZE_MIN = 0.80f;
constexpr float ROSTER_SIZE_MAX = 1.25f;
constexpr int CLUMSY_MIN = 1;
constexpr int CLUMSY_MAX = 10;
constexpr int NOSE_MAX = 10;

struct RosterRat
{
    int color = 0;            // índice em RatColor / RatColorName
    float speed = 1.0f;       // VEL base
    float size = 1.0f;        // TAM base
    int clumsy = 5;           // DES, 1 (firme) a 10 (desastrado)
    int nose = 0;             // FAR, 0 (nenhum) a 10
    float speedMod = 1.0f;    // efeitos permanentes acumulados (rasteira, treino, desgaste)
    int wins = 0;             // histórico público (pré-temporada + temporada)
    int races = 0;
    bool sponsored = false;   // patrocinado pelo jogador
    bool trainedThisRace = false;

    float EffectiveSpeed() const { return speed * speedMod; }
};

// Elenco de `count` ratos (1..MAX_RATS). Velocidades estratificadas (uma por faixa,
// embaralhadas) para garantir favoritos e azarões; demais atributos uniformes,
// com faro raro. Determinístico pela seed.
std::vector<RosterRat> GenerateRoster(int count, std::uint32_t seed);

float ClumsyNoiseDeg(int clumsy);  // 1 -> 1 grau ... 10 -> 15 graus
float NoseHomingDeg(int nose);     // 0 -> 0 ... 10 -> NOSE_MAX_DEG
constexpr float NOSE_MAX_DEG = 10.0f;

// Rótulos públicos (fonte do HUD: só A-Z, dígitos e pouca pontuação).
const char* SpeedLabel(float speed); // LENTO / MEDIO / RAPIDO
const char* SizeLabel(float size);   // P / M / G

// Maior fator de tamanho (<= upper) com que um rato de aresta ratSize * fator
// ainda alcança o objetivo do mapa (CheckReachable). Nunca menor que 1 se o
// tamanho base alcança; 0 se nem o base alcança.
float MaxSizeFactor(const TileMap& map, float ratSize, float upper);

// Configuração da corrida com os atributos do elenco: fatores de velocidade e
// traits. Tamanhos são limitados por MaxSizeFactor e, se o spawn não comportar
// todos, encolhidos até caber (no pior caso, todos no tamanho base).
RaceConfig RosterConfig(const RaceConfig& base, const std::vector<RosterRat>& roster, const TileMap& map);

// Ajusta os tamanhos de `cfg` até Validate passar: primeiro limita ao que o mapa
// comporta, depois aproxima os maiores de 1 em passos. Retorna o erro final de
// Validate (vazio se ficou válida).
std::string FitSizesToMap(RaceConfig& cfg, const TileMap& map);
