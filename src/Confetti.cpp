#include "Confetti.h"

#include <algorithm>
#include <cmath>

#include "Theme.h"

namespace {

// Em unidades de altura de tela (por segundo ou por segundo²)
constexpr float GRAVITY = 0.9f;
constexpr float DRAG = 2.5f;          // 1/s: velocidade terminal ~ GRAVITY / DRAG = 0.36 tela/s
constexpr float SPEED_MIN = 2.4f;
constexpr float SPEED_MAX = 3.4f;
constexpr float SWAY = 0.35f;         // aceleração lateral máxima
constexpr float ANGLE_MIN = 0.17f;    // ~10° da vertical, para dentro da tela
constexpr float ANGLE_MAX = 0.61f;    // ~35°
constexpr float PIECE_MIN = 0.008f;   // largura do papel
constexpr float PIECE_MAX = 0.014f;
constexpr float MAX_STEP = 0.1f;

} // namespace

std::array<glm::vec3, 5> ConfettiSystem::Palette(const glm::vec3& winnerColor)
{
    const glm::vec3 base = glm::clamp(winnerColor, glm::vec3(0.0f), glm::vec3(1.0f));
    return {base, glm::mix(base, glm::vec3(1.0f), 0.45f), base * 0.6f, theme::GOLD, theme::IVORY};
}

float ConfettiSystem::Random(float lo, float hi)
{
    return std::uniform_real_distribution<float>(lo, hi)(rng);
}

void ConfettiSystem::Clear()
{
    pieces.clear();
    emitTimeLeft = 0.0f;
    emitAccumulator = 0.0f;
}

void ConfettiSystem::Burst(const glm::vec2& screen, const glm::vec3& winnerColor, std::uint32_t seed)
{
    Clear();
    if (!(screen.x > 0.0f) || !(screen.y > 0.0f)) return;
    rng.seed(seed);
    palette = Palette(winnerColor);
    scale = screen.y;
    time = 0.0f;
    nextFromLeft = true;
    emitTimeLeft = EMIT_SECONDS;
    pieces.reserve(MAX_PIECES);
    for (int i = 0; i < INITIAL_SALVO; ++i) {
        Emit(screen, nextFromLeft);
        nextFromLeft = !nextFromLeft;
    }
}

void ConfettiSystem::Emit(const glm::vec2& screen, bool fromLeft)
{
    if (static_cast<int>(pieces.size()) >= MAX_PIECES) return;
    ConfettiPiece p;
    const float side = fromLeft ? 1.0f : -1.0f; // direção para dentro da tela
    p.position = glm::vec2(fromLeft ? Random(0.0f, 0.04f) * screen.x : screen.x * (1.0f - Random(0.0f, 0.04f)), 0.0f);
    const float tilt = Random(ANGLE_MIN, ANGLE_MAX);
    const float speed = Random(SPEED_MIN, SPEED_MAX) * scale;
    p.velocity = glm::vec2(side * std::sin(tilt), std::cos(tilt)) * speed;
    const float width = Random(PIECE_MIN, PIECE_MAX) * scale;
    p.size = glm::vec2(width, width * Random(1.6f, 2.4f));
    p.color = palette[static_cast<std::size_t>(std::uniform_int_distribution<int>(0, 4)(rng))];
    p.angle = Random(0.0f, 6.2831853f);
    p.spin = Random(-8.0f, 8.0f);
    p.flipPhase = Random(0.0f, 6.2831853f);
    p.flipSpeed = Random(4.0f, 12.0f);
    p.swayPhase = Random(0.0f, 6.2831853f);
    pieces.push_back(p);
}

void ConfettiSystem::Update(float deltaTime, const glm::vec2& screen)
{
    if (!(deltaTime > 0.0f)) return;
    const float dt = std::min(deltaTime, MAX_STEP);
    time += dt;

    const bool hasScreen = screen.x > 0.0f && screen.y > 0.0f;
    if (emitTimeLeft > 0.0f) {
        const float emitting = std::min(dt, emitTimeLeft);
        emitTimeLeft -= dt;
        if (emitTimeLeft < 0.0f) emitTimeLeft = 0.0f;
        emitAccumulator += emitting * PIECES_PER_SECOND;
        while (emitAccumulator >= 1.0f) {
            emitAccumulator -= 1.0f;
            if (hasScreen) Emit(screen, nextFromLeft);
            nextFromLeft = !nextFromLeft;
        }
    }

    const float damping = std::exp(-DRAG * dt);
    for (ConfettiPiece& p : pieces) {
        const float sway = std::sin(time * 3.0f + p.swayPhase) * SWAY * scale;
        p.velocity += glm::vec2(sway, -GRAVITY * scale) * dt;
        p.velocity *= damping;
        p.position += p.velocity * dt;
        p.angle += p.spin * dt;
        p.flipPhase += p.flipSpeed * dt;
    }

    // Sai por baixo (ou muito para o lado): some
    const float width = hasScreen ? screen.x : scale * 4.0f;
    pieces.erase(std::remove_if(pieces.begin(), pieces.end(),
                                [&](const ConfettiPiece& p) {
                                    const float margin = std::max(p.size.x, p.size.y) * 2.0f;
                                    return p.position.y < -margin || p.position.x < -0.25f * width ||
                                           p.position.x > 1.25f * width;
                                }),
                 pieces.end());
}
