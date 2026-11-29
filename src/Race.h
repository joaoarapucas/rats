#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Geometry.h"
#include "TileMap.h"

// Simulação da corrida (sem OpenGL, testável sem contexto).
//
// Sistema de coordenadas: o do TileMap (origem no canto inferior esquerdo,
// X para a direita, Y para cima, unidades do mundo).
//
// Regras:
//  - Todos os ratos são quadrados do mesmo tamanho e andam em linha reta com
//    velocidade de módulo constante; cada rato tem a sua (speed * speedFactors[i]).
//  - Paredes (tiles sólidos e tudo fora da grade) refletem o rato como o logo de
//    DVD: o movimento é resolvido um eixo por vez e a componente daquele eixo inverte.
//  - Dois ratos que se tocam trocam a componente da velocidade no eixo de menor
//    penetração (colisão elástica entre massas iguais).
//  - Após cada colisão a direção recebe um ruído angular pequeno e é afastada dos
//    eixos, para evitar vaivéns perfeitos; o módulo é renormalizado.
//  - Os ratos nascem em células de spawn ('S'); o portão ('=') é sólido só durante
//    a contagem regressiva.
//  - O primeiro rato que encosta num tile de objetivo ('G') vence e a corrida termina.

struct Rat
{
    std::string colorName;
    glm::vec3 color{1.0f};
    glm::vec2 position{0.0f}; // centro
    glm::vec2 velocity{0.0f};
    float speed = 0.0f;       // módulo da velocidade deste rato (constante na corrida)
};

struct RaceConfig
{
    float ratSize = 24.0f;            // aresta do quadrado
    float speed = 220.0f;             // velocidade base, unidades/segundo
    // Multiplicador da velocidade base por rato (índice = ordem das cores).
    // Vazio = todos 1.0; senão precisa ter ratCount valores em (0, 3].
    std::vector<float> speedFactors;
    float countdown = 3.0f;           // segundos antes da largada
    float collisionNoiseDeg = 3.0f;   // ruído angular máximo por colisão (±)
    float minAxisAngleDeg = 10.0f;    // ângulo mínimo entre a direção e os eixos
    float fixedTimeStep = 1.0f / 240.0f;
    int ratCount = 6;
    std::uint32_t seed = 1;

    float SpeedFactor(int rat) const;   // 1.0 se speedFactors estiver vazio
    float MaxSpeed() const;             // maior velocidade entre os ratos

    // Valida os parâmetros e se o mapa comporta `ratCount` ratos no spawn.
    // Retorna string vazia se for válido; caso contrário, o motivo.
    std::string Validate(const TileMap& map) const;
};

enum class RacePhase { Countdown, Running, Finished };

// Elenco: o rato de índice i tem sempre a mesma cor e nome.
constexpr int MAX_RATS = 8;
const char* RatColorName(int index); // "?" fora de [0, MAX_RATS)
glm::vec3 RatColor(int index);       // branco fora de [0, MAX_RATS)

namespace physics {

// Reconstrói o vetor com módulo `speed`, mantendo o quadrante, mas com ângulo de
// pelo menos `minAxisRad` em relação a qualquer eixo. Vetor nulo vira diagonal.
glm::vec2 NormalizeDirection(const glm::vec2& velocity, float speed, float minAxisRad);

// Rotaciona o vetor por `radians` (anti-horário).
glm::vec2 Rotate(const glm::vec2& v, float radians);

// Tira o rato de dentro dos tiles sólidos movendo-o apenas no eixo `axis`
// (0 = X, 1 = Y), para o lado do tile em que está o centro do rato. Se o rato
// se movia contra a parede, a componente da velocidade naquele eixo inverte.
// Supõe que a sobreposição surgiu de um deslocamento nesse eixo.
// Retorna true se houve rebote.
bool ResolveTiles(Rat& rat, float halfSize, const TileMap& map, bool gateClosed, int axis);

// Separa dois ratos sobrepostos pelo eixo de menor penetração e, se estiverem se
// aproximando nesse eixo, troca as componentes de velocidade. Retorna o eixo da
// separação (0 ou 1), ou -1 se não havia sobreposição. `bounced` indica se houve troca.
int ResolvePair(Rat& a, Rat& b, float halfSize, bool& bounced);

} // namespace physics

class Race
{
public:
    // A configuração deve ser válida para o mapa (ver RaceConfig::Validate).
    Race(const RaceConfig& config, const TileMap& map);

    // Reposiciona os ratos no spawn com novas direções e reinicia a contagem.
    void Reset(std::uint32_t seed);

    // Avança o tempo real: contagem regressiva e, depois, passos fixos de física.
    void Update(float deltaTime);

    // Encerra a contagem e larga imediatamente.
    void StartNow();

    // Um passo de física de duração `dt` (público para testes).
    void Step(float dt);

    RacePhase GetPhase() const { return phase; }
    bool IsGateClosed() const { return phase == RacePhase::Countdown; }
    float GetCountdownRemaining() const { return countdownRemaining; }
    float GetElapsed() const { return elapsed; }   // tempo de corrida, sem a contagem
    int GetWinner() const { return winner; }        // -1 enquanto ninguém venceu
    int GetBounceCount() const { return bounceCount; }

    const RaceConfig& GetConfig() const { return config; }
    const TileMap& GetMap() const { return map; }
    const std::vector<Rat>& GetRats() const { return rats; }
    std::vector<Rat>& GetRats() { return rats; } // para cenários de teste
    Rect GetRatRect(const Rat& rat) const;

    // Área do rato sobre tiles de objetivo.
    float GoalOverlap(const Rat& rat) const;

    // Posições de nascimento escolhidas gulosamente numa grade de meio tile dentro
    // das células de spawn, na ordem dada, sem sobrepor paredes (portão fechado), objetivo
    // ou outro rato. Para em `maxCount`.
    static std::vector<glm::vec2> PickSpawnPositions(const TileMap& map, float ratSize,
                                                     const std::vector<glm::ivec2>& cells, int maxCount);

private:
    void Bounce(Rat& rat);

    RaceConfig config;
    TileMap map;
    std::vector<Rat> rats;
    std::mt19937 rng;

    RacePhase phase = RacePhase::Countdown;
    float countdownRemaining = 0.0f;
    float accumulator = 0.0f;
    float elapsed = 0.0f;
    int winner = -1;
    int bounceCount = 0;
};
