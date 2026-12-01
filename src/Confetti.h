#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <vector>

#include <glm/glm.hpp>

// Confete da vitória (sem OpenGL, testável sem contexto).
//
// Coordenadas em pixels de tela, origem no canto inferior esquerdo, Y para cima
// (as mesmas do HUD). Dois "canhões" nos cantos de baixo atiram papéis para cima
// e para dentro durante EMIT_SECONDS; os papéis sobem, perdem velocidade pelo
// arrasto do ar, balançam de lado, giram e caem até sair por baixo da tela.
// Velocidades, gravidade e tamanhos são proporcionais à altura da tela no
// momento do disparo, para o efeito ser igual em qualquer resolução.

struct ConfettiPiece
{
    glm::vec2 position{0.0f};
    glm::vec2 velocity{0.0f};
    glm::vec2 size{0.0f};   // largura e altura do papel, em pixels
    glm::vec3 color{1.0f};
    float angle = 0.0f;     // rotação no plano da tela, radianos
    float spin = 0.0f;      // radianos por segundo
    float flipPhase = 0.0f; // papel virando: a largura visível é |cos(flipPhase)|
    float flipSpeed = 0.0f;
    float swayPhase = 0.0f;
};

class ConfettiSystem
{
public:
    static constexpr int MAX_PIECES = 400;
    static constexpr float EMIT_SECONDS = 1.2f;
    static constexpr int INITIAL_SALVO = 60;      // papéis criados já no disparo
    static constexpr float PIECES_PER_SECOND = 300.0f; // 60 + 1.2 * 300 > MAX_PIECES: o teto atua

    // Paleta: cor do vencedor (normal, clara e escura), dourado e branco.
    static std::array<glm::vec3, 5> Palette(const glm::vec3& winnerColor);

    // Começa uma nova chuva (descarta a anterior). Tela sem área não dispara.
    void Burst(const glm::vec2& screen, const glm::vec3& winnerColor, std::uint32_t seed);

    // Avança a simulação. `screen` é o tamanho atual (os canhões acompanham a
    // janela); dt é limitado a 0.1 s para um engasgo não teletransportar os papéis.
    void Update(float deltaTime, const glm::vec2& screen);

    void Clear();

    // true enquanto há papéis na tela ou os canhões ainda atiram.
    bool Active() const { return emitTimeLeft > 0.0f || !pieces.empty(); }
    const std::vector<ConfettiPiece>& Pieces() const { return pieces; }

private:
    void Emit(const glm::vec2& screen, bool fromLeft);
    float Random(float lo, float hi);

    std::vector<ConfettiPiece> pieces;
    std::array<glm::vec3, 5> palette{};
    std::mt19937 rng;
    float scale = 0.0f; // altura da tela no disparo
    float emitTimeLeft = 0.0f;
    float emitAccumulator = 0.0f;
    float time = 0.0f;
    bool nextFromLeft = true;
};
