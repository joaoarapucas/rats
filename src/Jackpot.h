#pragma once

#include <array>

// Caça-níquel de três rolos que mostra o progresso de um trabalho em
// background (odds, preparação da pista) no lugar de uma barra. Sem OpenGL.
//
// Os rolos giram desde o início; o rolo i começa a frear quando o progresso
// passa de (i + 1) / 3 e para sempre no 7. Mesmo que o progresso salte direto
// para 1, os rolos param em ordem, com um intervalo mínimo entre eles, e cada
// um gira um tempo mínimo: a animação nunca é cortada nem vira um "pisca".
enum class ReelSymbol { Seven = 0, Cheese, Bar, Rat, Dollar };

class JackpotReels
{
public:
    static constexpr int REELS = 3;
    static constexpr int SYMBOLS = 5;      // comprimento da fita (ReelSymbol)
    static constexpr float SPIN_SPEED = 18.0f;   // símbolos por segundo
    static constexpr float MIN_SPIN = 0.45f;     // segundos girando antes de o 1º rolo poder frear
    static constexpr float MIN_GAP = 0.35f;      // segundos entre as freadas (e entre as paradas)
    static constexpr float MIN_TRAVEL = 2.0f;    // símbolos percorridos na freada, no mínimo
    static constexpr float OVERSHOOT = 0.8f;     // quique ao parar (easeOutBack)

    JackpotReels() { Reset(); }

    // Volta aos três rolos girando, cada um numa posição diferente.
    void Reset();

    // Avança `dt` segundos com o progresso atual (fora de [0, 1] é limitado).
    void Update(float dt, float progress);

    // Posição contínua da fita do rolo, em símbolos, em [0, SYMBOLS).
    // O símbolo na linha de pagamento é round(Position) % SYMBOLS.
    float Position(int reel) const;
    ReelSymbol SymbolOnLine(int reel) const;

    // Velocidade relativa à de giro, em [0, 1] (para o borrão de movimento).
    float Speed(int reel) const;

    bool Braking(int reel) const;  // freando ou já parado
    bool Stopped(int reel) const;  // assentado no 7
    bool Done() const;             // os três parados
    float SecondsSinceDone() const; // 0 enquanto não terminou

    // Instante (desde o Reset) em que o rolo parou; < 0 se ainda não parou.
    float StopTime(int reel) const;

private:
    struct Reel
    {
        float position = 0.0f; // contínua (não reduzida módulo SYMBOLS)
        bool braking = false;
        bool stopped = false;
        float brakeStart = 0.0f, brakeFrom = 0.0f, brakeTo = 0.0f, brakeDuration = 1.0f;
        float stopTime = -1.0f;
        float speed = 1.0f;
    };

    void StartBrake(Reel& reel);

    std::array<Reel, REELS> reels;
    float clock = 0.0f;
    float doneSince = -1.0f;
};
