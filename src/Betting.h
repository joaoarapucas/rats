#pragma once

#include <random>
#include <vector>

// Apostas: stats de velocidade, odds e carteira (sem OpenGL, testável sem contexto).

// Sorteia um multiplicador de velocidade por rato, uniforme em [1 - spread, 1 + spread].
// `spread` é limitado a [0, 0.9].
std::vector<float> RollSpeedFactors(int count, float spread, std::mt19937& rng);

struct OddsTable
{
    int samples = 0;                 // corridas simuladas que entraram na conta
    std::vector<int> wins;           // vitórias de cada rato nessas corridas
    std::vector<float> probability;  // probabilidade estimada (suavizada) de cada rato
    std::vector<float> odds;         // odd decimal: acertar devolve aposta x odd
};

// Converte vitórias em odds.
//   p_i   = (wins_i + 1) / (samples + n)       suavização de Laplace: quem não
//                                               venceu nenhuma simulação ainda tem odd finita
//   odd_i = max(MIN_ODD, floor(100 * (1 - houseEdge) / p_i) / 100)
// `houseEdge` (margem da casa) é limitada a [0, 0.5].
constexpr float MIN_ODD = 1.01f;
OddsTable ComputeOdds(const std::vector<int>& wins, float houseEdge);

// Odds a partir de probabilidades já estimadas (mesmo arredondamento de
// ComputeOdds). `samples` fica 0 e `wins` vazio. Probabilidades não positivas ou
// inválidas viram a menor positiva da lista (ou 1/n se não houver nenhuma).
OddsTable OddsFromProbabilities(const std::vector<float>& probability, float houseEdge);

// Probabilidade pelo histórico, com suavização de Laplace: (wins_i + 1) / (races + n).
std::vector<float> HistoryProbabilities(const std::vector<int>& wins, int races);

// weightA * a + (1 - weightA) * b, renormalizado para somar 1. `weightA` é
// limitado a [0, 1]; tamanhos diferentes devolvem `a`.
std::vector<float> BlendProbabilities(const std::vector<float>& a, const std::vector<float>& b, float weightA);

// Valor recebido ao acertar: floor(stake * odd), com a odd arredondada para
// centésimos (como é exibida). Aposta não positiva rende 0.
int Payout(int stake, float odd);

struct Wallet
{
    int startingBalance = 100;
    int balance = 100;

    // Saldo zerado volta ao inicial ("falência" não encerra o jogo).
    // Retorna true se recarregou.
    bool RefillIfBroke();
};
