// Testes da simulação do confete da vitória.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

#include "Confetti.h"
#include "TestCheck.h"
#include "Theme.h"

namespace {

const glm::vec2 SCREEN(1024.0f, 768.0f);
const glm::vec3 WINNER(0.85f, 0.20f, 0.20f);

void Run(ConfettiSystem& c, float seconds, float dt = 1.0f / 60.0f, glm::vec2 screen = SCREEN)
{
    for (float t = 0.0f; t < seconds; t += dt) c.Update(dt, screen);
}

bool InPalette(const glm::vec3& color, const std::array<glm::vec3, 5>& palette)
{
    return std::find(palette.begin(), palette.end(), color) != palette.end();
}

void TestBurst()
{
    ConfettiSystem c;
    CHECK(!c.Active());
    CHECK(c.Pieces().empty());

    c.Burst(SCREEN, WINNER, 42);
    CHECK(c.Active());
    CHECK(static_cast<int>(c.Pieces().size()) == ConfettiSystem::INITIAL_SALVO);

    const auto palette = ConfettiSystem::Palette(WINNER);
    bool inside = true, upward = true, colors = true, sized = true;
    int left = 0, right = 0;
    for (const ConfettiPiece& p : c.Pieces()) {
        inside &= p.position.x >= 0.0f && p.position.x <= SCREEN.x && p.position.y >= 0.0f &&
                  p.position.y <= SCREEN.y;
        upward &= p.velocity.y > 0.0f;
        // Para dentro: quem sai da esquerda vai para a direita e vice-versa
        if (p.position.x < SCREEN.x * 0.5f) {
            ++left;
            upward &= p.velocity.x > 0.0f;
        } else {
            ++right;
            upward &= p.velocity.x < 0.0f;
        }
        colors &= InPalette(p.color, palette);
        sized &= p.size.x > 0.0f && p.size.y > p.size.x && p.size.y < SCREEN.y * 0.05f;
    }
    CHECK(inside);
    CHECK(upward);
    CHECK(colors);
    CHECK(sized);
    CHECK(left == right); // canhões alternados

    // A paleta contém a cor do vencedor, dourado e branco
    CHECK(palette[0] == WINNER);
    CHECK(InPalette(theme::GOLD, palette));
}

void TestNoScreen()
{
    ConfettiSystem c;
    c.Burst(glm::vec2(0.0f, 0.0f), WINNER, 1);
    CHECK(!c.Active());
    c.Burst(glm::vec2(800.0f, 0.0f), WINNER, 1);
    CHECK(c.Pieces().empty());
    c.Burst(glm::vec2(std::nanf(""), 600.0f), WINNER, 1);
    CHECK(!c.Active());
    c.Update(0.1f, SCREEN);
    CHECK(c.Pieces().empty());
}

void TestDeterministic()
{
    ConfettiSystem a, b, other;
    a.Burst(SCREEN, WINNER, 7);
    b.Burst(SCREEN, WINNER, 7);
    other.Burst(SCREEN, WINNER, 8);
    Run(a, 1.5f);
    Run(b, 1.5f);
    Run(other, 1.5f);
    bool same = a.Pieces().size() == b.Pieces().size();
    for (std::size_t i = 0; same && i < a.Pieces().size(); ++i)
        same = a.Pieces()[i].position == b.Pieces()[i].position && a.Pieces()[i].color == b.Pieces()[i].color;
    CHECK(same);
    bool differs = a.Pieces().size() != other.Pieces().size();
    for (std::size_t i = 0; !differs && i < a.Pieces().size(); ++i)
        differs = a.Pieces()[i].position != other.Pieces()[i].position;
    CHECK(differs);
}

void TestPhysics()
{
    ConfettiSystem c;
    c.Burst(SCREEN, WINNER, 3);

    // Sobe bem alto (pelo menos meia tela) e depois cai
    float peak = 0.0f;
    for (int i = 0; i < 120; ++i) {
        c.Update(1.0f / 60.0f, SCREEN);
        for (const ConfettiPiece& p : c.Pieces()) peak = std::max(peak, p.position.y);
    }
    CHECK(peak > SCREEN.y * 0.5f);

    // Ao fim da emissão todos estão caindo, devagar (arrasto)
    Run(c, 1.5f);
    bool falling = !c.Pieces().empty();
    bool slow = true;
    for (const ConfettiPiece& p : c.Pieces()) {
        falling &= p.velocity.y < 0.0f;
        slow &= std::fabs(p.velocity.y) < SCREEN.y * 0.6f;
    }
    CHECK(falling);
    CHECK(slow);

    // Gira e vira
    ConfettiSystem d;
    d.Burst(SCREEN, WINNER, 4);
    const ConfettiPiece before = d.Pieces().front();
    d.Update(0.05f, SCREEN);
    const ConfettiPiece after = d.Pieces().front();
    CHECK(after.angle != before.angle || before.spin == 0.0f);
    CHECK(after.flipPhase > before.flipPhase);
}

void TestEmissionAndEnd()
{
    ConfettiSystem c;
    c.Burst(SCREEN, WINNER, 11);
    std::size_t most = 0;
    for (float t = 0.0f; t < ConfettiSystem::EMIT_SECONDS + 0.05f; t += 1.0f / 60.0f) {
        c.Update(1.0f / 60.0f, SCREEN);
        most = std::max(most, c.Pieces().size());
    }
    // Emitiu bem mais que a salva inicial e respeitou o limite
    CHECK(most > static_cast<std::size_t>(ConfettiSystem::INITIAL_SALVO) * 3);
    CHECK(most == static_cast<std::size_t>(ConfettiSystem::MAX_PIECES)); // a emissão encosta no teto
    const std::size_t afterEmission = c.Pieces().size();
    c.Update(1.0f / 60.0f, SCREEN);
    CHECK(c.Pieces().size() <= afterEmission); // nada novo depois da emissão

    // Em algum tempo tudo sai por baixo e o sistema desliga
    Run(c, 20.0f);
    CHECK(c.Pieces().empty());
    CHECK(!c.Active());

    // dt gigante não teletransporta (limitado a 0.1 s)
    ConfettiSystem d;
    d.Burst(SCREEN, WINNER, 5);
    d.Update(1000.0f, SCREEN);
    ConfettiSystem clamped;
    clamped.Burst(SCREEN, WINNER, 5);
    clamped.Update(0.1f, SCREEN);
    bool sameAsClamped = d.Pieces().size() == clamped.Pieces().size();
    for (std::size_t i = 0; sameAsClamped && i < d.Pieces().size(); ++i)
        sameAsClamped = d.Pieces()[i].position == clamped.Pieces()[i].position;
    CHECK(sameAsClamped);
    d.Update(-1.0f, SCREEN); // ignorado
    d.Update(std::nanf(""), SCREEN);
    CHECK(d.Active());

    // Novo disparo descarta o anterior; Clear desliga
    d.Burst(SCREEN, WINNER, 6);
    CHECK(static_cast<int>(d.Pieces().size()) == ConfettiSystem::INITIAL_SALVO);
    d.Clear();
    CHECK(!d.Active());

    // Janela minimizada durante a emissão: não cria papéis novos, mas os existentes seguem
    ConfettiSystem e;
    e.Burst(SCREEN, WINNER, 9);
    e.Update(0.5f, glm::vec2(0.0f));
    CHECK(static_cast<int>(e.Pieces().size()) <= ConfettiSystem::INITIAL_SALVO);
}

} // namespace

int main()
{
    TestBurst();
    TestNoScreen();
    TestDeterministic();
    TestPhysics();
    TestEmissionAndEnd();
    return TestSummary("ConfettiTest");
}
