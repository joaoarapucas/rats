#pragma once

#include <cstdint>

#include "Race.h"
#include "TileMap.h"

// Escolha de seed por pré-simulação (sem OpenGL).
//
// A corrida é determinística dada a seed: Race::Update só avança em passos fixos,
// então a corrida exibida em tempo real repete exatamente a pré-simulada. Aqui os
// mesmos passos rodam num laço, sem renderização nem espera, para descobrir a
// duração de cada seed antes de mostrá-la.

struct SimulationResult
{
    bool finished = false;
    float duration = 0.0f; // tempo de corrida simulado (sem a contagem regressiva)
    int winner = -1;
};

// Roda a corrida da seed até alguém vencer ou até passar de `limit` segundos simulados.
// `config` deve ser válida para o mapa; a contagem regressiva é ignorada.
SimulationResult SimulateRace(const RaceConfig& config, const TileMap& map, std::uint32_t seed, float limit);

struct SeedSearchResult
{
    std::uint32_t seed = 0;
    float duration = 0.0f;
    int winner = -1;
    int attempts = 0;
    bool inWindow = false;  // false: nenhuma seed caiu na faixa; é a mais próxima encontrada
    bool finished = false;  // false: nem a melhor candidata terminou (todas passaram do máximo)
};

// Testa as seeds firstSeed, firstSeed + 1, ... e devolve a primeira cuja duração
// cai em `window`. Cada candidata é abortada ao passar de window.max. Para ao
// esgotar `maxAttempts` (>= 1) ou `timeBudgetSeconds` de relógio (sempre testa
// ao menos uma). Sem acerto, devolve a candidata terminada mais próxima da faixa;
// se nenhuma terminou, a primeira testada.
SeedSearchResult FindSeed(const RaceConfig& config, const TileMap& map, const DurationWindow& window,
                          std::uint32_t firstSeed, int maxAttempts, double timeBudgetSeconds);
