// Testes do caça-níquel que substitui a barra de progresso (sem OpenGL).
#include <cmath>
#include <cstdio>

#include "Jackpot.h"
#include "TestCheck.h"

namespace {

constexpr float DT = 1.0f / 60.0f;

// Roda até `seconds` com progresso fixo
void Run(JackpotReels& j, float seconds, float progress)
{
    for (float t = 0.0f; t < seconds; t += DT) j.Update(DT, progress);
}

void TestSpinsWithoutProgress()
{
    JackpotReels j;
    const float start = j.Position(0);
    Run(j, 5.0f, 0.0f);
    for (int r = 0; r < JackpotReels::REELS; ++r) {
        CHECK(!j.Braking(r));
        CHECK(!j.Stopped(r));
        CHECK(j.Speed(r) == 1.0f);
        CHECK(j.Position(r) >= 0.0f && j.Position(r) < static_cast<float>(JackpotReels::SYMBOLS));
    }
    CHECK(!j.Done());
    CHECK(j.SecondsSinceDone() == 0.0f);
    j.Update(DT, 0.0f);
    CHECK(j.Position(0) != start); // continua girando
}

void TestThresholds()
{
    JackpotReels j;
    // Logo abaixo de 1/3: ninguém freia
    Run(j, 2.0f, 0.33f);
    CHECK(!j.Braking(0) && !j.Braking(1) && !j.Braking(2));
    // 1/3: só o primeiro
    Run(j, 3.0f, 1.0f / 3.0f);
    CHECK(j.Stopped(0) && !j.Braking(1) && !j.Braking(2));
    CHECK(j.SymbolOnLine(0) == ReelSymbol::Seven);
    CHECK(std::abs(j.Position(0)) < 1e-4f); // exatamente no 7
    // 2/3: o segundo
    Run(j, 3.0f, 0.7f);
    CHECK(j.Stopped(1) && !j.Braking(2));
    CHECK(!j.Done());
    // 1: o terceiro
    Run(j, 3.0f, 1.0f);
    CHECK(j.Stopped(2));
    CHECK(j.Done());
    for (int r = 0; r < JackpotReels::REELS; ++r) {
        CHECK(j.SymbolOnLine(r) == ReelSymbol::Seven);
        CHECK(j.Speed(r) == 0.0f);
    }
    CHECK(j.SecondsSinceDone() > 0.5f);
}

void TestJumpToFull()
{
    // O trabalho termina antes do primeiro quadro: ainda assim, giro mínimo e paradas em ordem
    JackpotReels j;
    float t = 0.0f;
    float brake[3] = {-1.0f, -1.0f, -1.0f};
    while (!j.Done() && t < 10.0f) {
        j.Update(DT, 1.0f);
        t += DT;
        for (int r = 0; r < 3; ++r)
            if (brake[r] < 0.0f && j.Braking(r)) brake[r] = t;
    }
    CHECK(j.Done());
    CHECK(brake[0] >= JackpotReels::MIN_SPIN - 1e-4f);
    CHECK(brake[1] - brake[0] >= JackpotReels::MIN_GAP - DT);
    CHECK(brake[2] - brake[1] >= JackpotReels::MIN_GAP - DT);
    CHECK(j.StopTime(1) - j.StopTime(0) >= JackpotReels::MIN_GAP - DT); // param da esquerda para a direita
    CHECK(j.StopTime(2) - j.StopTime(1) >= JackpotReels::MIN_GAP - DT);
    CHECK(t < 3.5f); // a animação toda é curta (estande: sessões rápidas)
    CHECK(t > 1.0f); // mas dá para ver
}

// Em qualquer posição inicial da fita: paradas em ordem e animação curta
void TestOrderForAnyPhase()
{
    bool ordered = true, quick = true;
    for (int pre = 0; pre < 300; ++pre) {
        JackpotReels j;
        for (int k = 0; k < pre; ++k) j.Update(1.0f / 300.0f, 0.0f);
        float t = 0.0f;
        while (!j.Done() && t < 20.0f) {
            j.Update(DT, 1.0f);
            t += DT;
        }
        ordered &= j.StopTime(0) < j.StopTime(1) && j.StopTime(1) < j.StopTime(2);
        quick &= t < 3.5f;
    }
    CHECK(ordered);
    CHECK(quick);
}

void TestSmoothBrake()
{
    // Na freada a fita nunca anda mais que na rotação e nunca volta mais que o quique
    JackpotReels j;
    Run(j, 1.0f, 0.0f);
    float previous = j.Position(0);
    float maxStep = 0.0f, minStep = 0.0f;
    for (int i = 0; i < 300; ++i) {
        j.Update(DT, 1.0f);
        float step = j.Position(0) - previous;
        const float n = static_cast<float>(JackpotReels::SYMBOLS);
        if (step < -n * 0.5f) step += n; // volta da fita
        if (step > n * 0.5f) step -= n;
        maxStep = std::max(maxStep, step);
        minStep = std::min(minStep, step);
        previous = j.Position(0);
    }
    CHECK(maxStep <= JackpotReels::SPIN_SPEED * DT * 1.05f);
    CHECK(minStep > -0.2f); // quique pequeno
    CHECK(j.Stopped(0));
}

void TestRobustness()
{
    JackpotReels j;
    j.Update(-1.0f, 1.0f);     // dt negativo: ignorado
    j.Update(NAN, 1.0f);       // NaN: ignorado
    j.Update(DT, NAN);         // progresso NaN vira 0
    CHECK(!j.Braking(0));
    j.Update(100.0f, 7.0f);    // dt enorme é limitado, progresso > 1 também
    CHECK(!j.Done());
    Run(j, 5.0f, 7.0f);
    CHECK(j.Done());
    j.Reset();
    CHECK(!j.Done() && !j.Braking(0) && j.SecondsSinceDone() == 0.0f);
    CHECK(j.StopTime(0) < 0.0f);
}

} // namespace

int main()
{
    TestSpinsWithoutProgress();
    TestThresholds();
    TestJumpToFull();
    TestOrderForAnyPhase();
    TestSmoothBrake();
    TestRobustness();
    return TestSummary("JackpotTest");
}
