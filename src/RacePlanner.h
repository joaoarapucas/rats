#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include "Betting.h"
#include "Race.h"
#include "TileMap.h"

// Planejamento de uma corrida com aposta (sem OpenGL).
//
// Fixa os stats de velocidade (sorteados, ou os de `config.speedFactors` se vierem
// preenchidos, como no elenco da temporada) e estima as odds por Monte Carlo: simula muitas
// seeds de corrida com esses stats, descarta as que terminam fora da faixa de
// duração e conta as vitórias. A corrida de verdade é sorteada entre essas mesmas
// amostras aceitas, então vem exatamente da distribuição usada nas odds.
// Tudo é decidido antes da aposta e não depende dela.

struct PlanOptions
{
    int targetSamples = 200;    // amostras aceitas desejadas para as odds
    int maxAttempts = 20000;    // simulações no máximo
    double timeBudget = 15.0;   // segundos de relógio no máximo
    int threads = 0;            // 0 = std::thread::hardware_concurrency()
    float speedSpread = 0.15f;  // fatores de velocidade em [1 - spread, 1 + spread]
    float houseEdge = 0.05f;    // margem da casa nas odds
};

struct RacePlan
{
    std::vector<float> speedFactors; // um por rato, na ordem das cores
    OddsTable odds;
    std::uint32_t raceSeed = 0;
    float predictedDuration = 0.0f;  // só para a checagem de determinismo; nunca exibir
    int predictedWinner = -1;        // idem
    bool predictionValid = false;    // false se a corrida escolhida não terminou na simulação
    int attempts = 0;                // simulações consideradas
    int accepted = 0;                // amostras dentro da faixa usadas nas odds
    std::vector<int> acceptedWinners; // vencedor de cada amostra aceita, em ordem (histórico simulado)
    bool inWindow = false;           // a corrida escolhida termina dentro da faixa
    bool cancelled = false;

    // Configuração da corrida a ser exibida (base + fatores + seed escolhida).
    RaceConfig MakeRaceConfig(const RaceConfig& base) const;
};

// `config` deve ser válida para o mapa (os fatores sorteados respeitam Validate
// se speedSpread <= 0.9 e a velocidade base passar com folga). `progress`
// (opcional) recebe o número de amostras aceitas até agora; `cancel` (opcional)
// interrompe entre simulações. O resultado é determinístico para uma mesma
// `planSeed`, independentemente do número de threads, enquanto o orçamento de
// tempo não for atingido.
RacePlan PlanRace(const RaceConfig& config, const TileMap& map, const DurationWindow& window,
                  std::uint32_t planSeed, const PlanOptions& options, std::atomic<int>* progress = nullptr,
                  const std::atomic<bool>* cancel = nullptr);
