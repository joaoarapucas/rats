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
//  - Os ratos são quadrados (aresta ratSize * traits[i].sizeFactor) e andam em
//    linha reta com velocidade de módulo constante; cada rato tem a sua
//    (speed * speedFactors[i]).
//  - Paredes (tiles sólidos e tudo fora da grade) refletem o rato como o logo de
//    DVD: o movimento é resolvido um eixo por vez e a componente daquele eixo inverte.
//  - Dois ratos que se tocam trocam a componente da velocidade no eixo de menor
//    penetração (colisão elástica entre massas iguais).
//  - Após cada colisão a direção recebe um ruído angular (do rato) e, se o rato
//    tiver faro, gira até homingDeg em direção ao objetivo mais próximo; depois é
//    afastada dos eixos e o módulo é renormalizado.
//  - Rato atordoado (cochilo programado ou ratoeira) fica parado: não anda, não
//    troca velocidade e não é empurrado; quem bate nele rebate como numa parede.
//  - Ratoeira: zona quadrada que atordoa só o rato alvo, uma vez, e some.
//  - Os ratos nascem em células de spawn ('S'); o portão ('=') é sólido só durante
//    a contagem regressiva.
//  - O primeiro rato que encosta num tile de objetivo ('G') vence e a corrida termina.

struct Rat
{
    std::string colorName;
    glm::vec3 color{1.0f};
    glm::vec2 position{0.0f}; // centro
    glm::vec2 velocity{0.0f}; // durante o atordoamento guarda a direção de antes
    float speed = 0.0f;       // módulo da velocidade deste rato (constante na corrida)
    float halfSize = 12.0f;   // meia aresta do quadrado
    float noiseDeg = 0.0f;    // ruído angular máximo por colisão (±)
    float homingDeg = 0.0f;   // giro máximo em direção ao objetivo por colisão
    float stunAt = -1.0f;     // instante do cochilo (tempo de corrida); < 0 = nunca
    float stunDuration = 0.0f;
    float stunRemaining = 0.0f; // > 0 enquanto atordoado

    bool IsStunned() const { return stunRemaining > 0.0f; }
};

// Atributos extras de um rato além da velocidade. Os valores padrão reproduzem
// o comportamento clássico (mesmo tamanho, ruído global, sem faro nem cochilo).
struct RatTraits
{
    float sizeFactor = 1.0f;    // multiplica ratSize; (0, 2]
    float noiseDeg = -1.0f;     // < 0 = usa RaceConfig::collisionNoiseDeg; senão [0, 45]
    float homingDeg = 0.0f;     // [0, 45]
    float stunAt = -1.0f;       // < 0 = sem cochilo
    float stunDuration = 0.0f;  // [0, 60]
};

// Ratoeira: quadrado de aresta RaceConfig::trapSize centrado em `position`.
// Atordoa só o rato `rat`, na primeira vez que ele encosta, e some.
struct Trap
{
    glm::vec2 position{0.0f};
    int rat = -1;
};

struct RaceConfig
{
    float ratSize = 24.0f;            // aresta do quadrado
    float speed = 220.0f;             // velocidade base, unidades/segundo
    // Multiplicador da velocidade base por rato (índice = ordem das cores).
    // Vazio = todos 1.0; senão precisa ter ratCount valores em (0, 3].
    std::vector<float> speedFactors;
    // Atributos por rato (índice = ordem das cores). Vazio = todos padrão; senão
    // precisa ter ratCount valores.
    std::vector<RatTraits> traits;
    std::vector<Trap> traps;
    float trapSize = 12.0f;           // aresta da ratoeira
    float trapStun = 1.5f;            // segundos parado ao cair na ratoeira
    float countdown = 3.0f;           // segundos antes da largada
    float collisionNoiseDeg = 3.0f;   // ruído angular máximo por colisão (±)
    float minAxisAngleDeg = 10.0f;    // ângulo mínimo entre a direção e os eixos
    float fixedTimeStep = 1.0f / 240.0f;
    int ratCount = 6;
    std::uint32_t seed = 1;

    float SpeedFactor(int rat) const;   // 1.0 se speedFactors estiver vazio
    float MaxSpeed() const;             // maior velocidade entre os ratos
    RatTraits Traits(int rat) const;    // padrão se traits estiver vazio
    float RatSize(int rat) const;       // ratSize * sizeFactor
    float MinRatSize() const;           // menor aresta entre os ratos
    std::vector<float> RatSizes() const;

    // Valida os parâmetros e se o mapa comporta `ratCount` ratos no spawn.
    // Retorna string vazia se for válido; caso contrário, o motivo.
    std::string Validate(const TileMap& map) const;
};

enum class RacePhase { Countdown, Running, Finished };

// Elenco: o rato de índice i tem sempre a mesma cor, nome e sprite.
constexpr int MAX_RATS = 8;
const char* RatColorName(int index);  // "?" fora de [0, MAX_RATS)
glm::vec3 RatColor(int index);        // branco fora de [0, MAX_RATS)
const char* RatSpriteName(int index); // arquivo assets/rats/<nome>.gif; "?" fora de [0, MAX_RATS)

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
// separação (0 ou 1), ou -1 se não havia sobreposição. `bounced` indica se houve
// troca (ou rebote contra um rato atordoado).
// Rato atordoado é fixo: o outro leva a separação inteira e, se vinha contra
// ele, inverte a componente daquele eixo. Dois atordoados dividem a separação.
int ResolvePair(Rat& a, Rat& b, float halfA, float halfB, bool& bounced);
inline int ResolvePair(Rat& a, Rat& b, float halfSize, bool& bounced)
{
    return ResolvePair(a, b, halfSize, halfSize, bounced);
}

// Gira `v` em direção a `target` (direção desejada) por no máximo `maxRad`.
glm::vec2 RotateTowards(const glm::vec2& v, const glm::vec2& target, float maxRad);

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

    // Ratoeiras ainda armadas.
    const std::vector<Trap>& GetTraps() const { return traps; }
    Rect GetTrapRect(const Trap& trap) const;

    // Posições de nascimento escolhidas gulosamente numa grade de meio tile dentro
    // das células de spawn, na ordem dada, sem sobrepor paredes (portão fechado), objetivo
    // ou outro rato. Para em `maxCount`.
    static std::vector<glm::vec2> PickSpawnPositions(const TileMap& map, float ratSize,
                                                     const std::vector<glm::ivec2>& cells, int maxCount);

    // Versão com um tamanho por rato: os maiores escolhem primeiro (empate na
    // ordem dos índices). Devolve uma posição por rato, na ordem de `sizes`, ou
    // vazio se não couberem todos. Com tamanhos iguais coincide com a versão acima.
    static std::vector<glm::vec2> PickSpawnPositionsSized(const TileMap& map, const std::vector<float>& sizes,
                                                          const std::vector<glm::ivec2>& cells);

private:
    void Bounce(Rat& rat);
    glm::vec2 NearestGoal(const glm::vec2& from) const;

    RaceConfig config;
    TileMap map;
    std::vector<Rat> rats;
    std::vector<Trap> traps;
    std::vector<glm::vec2> goalCenters;
    std::mt19937 rng;

    RacePhase phase = RacePhase::Countdown;
    float countdownRemaining = 0.0f;
    float accumulator = 0.0f;
    float elapsed = 0.0f;
    int winner = -1;
    int bounceCount = 0;
};
