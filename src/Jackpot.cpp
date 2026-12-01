#include "Jackpot.h"

#include <algorithm>
#include <cmath>

namespace {

// easeOutBack: sai rápido, passa um pouco do alvo e volta para assentar nele
float EaseOutBack(float u, float c1)
{
    const float c3 = c1 + 1.0f;
    const float v = u - 1.0f;
    return 1.0f + c3 * v * v * v + c1 * v * v;
}

// Derivada de EaseOutBack em u = 0: 3 * c3 - 2 * c1 = c1 + 3
float EaseOutBackStartSlope(float c1)
{
    return c1 + 3.0f;
}

float Wrap(float position)
{
    const float n = static_cast<float>(JackpotReels::SYMBOLS);
    float p = std::fmod(position, n);
    if (p < 0.0f) p += n;
    return p;
}

} // namespace

void JackpotReels::Reset()
{
    clock = 0.0f;
    doneSince = -1.0f;
    for (int i = 0; i < REELS; ++i) {
        Reel& r = reels[static_cast<std::size_t>(i)];
        r = Reel{};
        r.position = 1.3f + 1.7f * static_cast<float>(i); // rolos desencontrados
    }
}

void JackpotReels::StartBrake(Reel& r)
{
    r.braking = true;
    r.brakeStart = clock;
    r.brakeFrom = r.position;
    // Próximo 7 (múltiplo de SYMBOLS) a pelo menos MIN_TRAVEL símbolos de distância
    const float n = static_cast<float>(SYMBOLS);
    r.brakeTo = std::ceil((r.position + MIN_TRAVEL) / n) * n;
    // Duração que mantém a velocidade contínua no início da freada
    auto duration = [&] { return EaseOutBackStartSlope(OVERSHOOT) * (r.brakeTo - r.brakeFrom) / SPIN_SPEED; };
    r.brakeDuration = duration();
    // Os rolos param da esquerda para a direita: se este assentaria antes do
    // anterior, dá mais uma volta na fita
    const std::size_t index = static_cast<std::size_t>(&r - reels.data());
    if (index > 0) {
        const Reel& previous = reels[index - 1];
        const float previousEnd = previous.brakeStart + previous.brakeDuration;
        while (clock + r.brakeDuration < previousEnd + MIN_GAP) {
            r.brakeTo += n;
            r.brakeDuration = duration();
        }
    }
}

void JackpotReels::Update(float dt, float progress)
{
    if (!(dt > 0.0f)) return;
    dt = std::min(dt, 0.25f); // quadro travado não pula a animação inteira
    clock += dt;
    progress = std::clamp(std::isfinite(progress) ? progress : 0.0f, 0.0f, 1.0f);

    for (int i = 0; i < REELS; ++i) {
        Reel& r = reels[static_cast<std::size_t>(i)];
        if (!r.braking) {
            const float threshold = static_cast<float>(i + 1) / static_cast<float>(REELS);
            const bool reached = progress >= threshold - 1e-6f;
            const bool previousReady = i == 0 || (reels[static_cast<std::size_t>(i - 1)].braking &&
                                                  clock - reels[static_cast<std::size_t>(i - 1)].brakeStart >= MIN_GAP);
            if (reached && previousReady && clock >= MIN_SPIN) StartBrake(r);
        }
        if (!r.braking) {
            r.position += SPIN_SPEED * dt;
            r.speed = 1.0f;
        } else if (!r.stopped) {
            const float u = std::min(1.0f, (clock - r.brakeStart) / r.brakeDuration);
            const float previous = r.position;
            r.position = r.brakeFrom + (r.brakeTo - r.brakeFrom) * EaseOutBack(u, OVERSHOOT);
            r.speed = std::clamp(std::abs(r.position - previous) / (SPIN_SPEED * dt), 0.0f, 1.0f);
            if (u >= 1.0f) {
                r.position = r.brakeTo;
                r.stopped = true;
                r.stopTime = clock;
                r.speed = 0.0f;
            }
        }
    }
    if (doneSince < 0.0f && Done()) doneSince = clock;
}

float JackpotReels::Position(int reel) const
{
    return Wrap(reels[static_cast<std::size_t>(reel)].position);
}

ReelSymbol JackpotReels::SymbolOnLine(int reel) const
{
    const int index = static_cast<int>(std::lround(Position(reel))) % SYMBOLS;
    return static_cast<ReelSymbol>(index);
}

float JackpotReels::Speed(int reel) const
{
    return reels[static_cast<std::size_t>(reel)].speed;
}

bool JackpotReels::Braking(int reel) const
{
    return reels[static_cast<std::size_t>(reel)].braking;
}

bool JackpotReels::Stopped(int reel) const
{
    return reels[static_cast<std::size_t>(reel)].stopped;
}

bool JackpotReels::Done() const
{
    return std::all_of(reels.begin(), reels.end(), [](const Reel& r) { return r.stopped; });
}

float JackpotReels::SecondsSinceDone() const
{
    return doneSince < 0.0f ? 0.0f : clock - doneSince;
}

float JackpotReels::StopTime(int reel) const
{
    return reels[static_cast<std::size_t>(reel)].stopTime;
}
