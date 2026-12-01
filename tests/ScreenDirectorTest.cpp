// Testes do diretor de telas: fase exibida, retenção do jackpot e transições.
#include <cmath>

#include "ScreenDirector.h"
#include "TestCheck.h"

namespace {

constexpr float DT = 1.0f / 60.0f;

void Run(ScreenDirector& d, float seconds, GamePhase actual, bool settled)
{
    for (float t = 0.0f; t < seconds; t += DT) d.Update(DT, actual, settled);
}

void TestMapping()
{
    CHECK(ScreenOf(GamePhase::Racing) == Screen::Arena);
    CHECK(ScreenOf(GamePhase::Result) == Screen::Arena);
    for (GamePhase p : {GamePhase::Lobby, GamePhase::Preparing, GamePhase::Handoff, GamePhase::Backstage,
                        GamePhase::Betting, GamePhase::Resolving, GamePhase::SeasonOver})
        CHECK(ScreenOf(p) == Screen::Table);
    CHECK(IsLoadingPhase(GamePhase::Preparing) && IsLoadingPhase(GamePhase::Resolving));
    CHECK(!IsLoadingPhase(GamePhase::Betting));

    CHECK(TransitionBetween(GamePhase::Betting, GamePhase::Racing) == TransitionStyle::Chips);
    CHECK(TransitionBetween(GamePhase::Result, GamePhase::Preparing) == TransitionStyle::Chips);
    CHECK(TransitionBetween(GamePhase::Result, GamePhase::SeasonOver) == TransitionStyle::Chips);
    CHECK(TransitionBetween(GamePhase::Resolving, GamePhase::Racing) == TransitionStyle::Chips);
    CHECK(TransitionBetween(GamePhase::Backstage, GamePhase::Betting) == TransitionStyle::Cards);
    CHECK(TransitionBetween(GamePhase::Betting, GamePhase::Backstage) == TransitionStyle::Cards);
    CHECK(TransitionBetween(GamePhase::Lobby, GamePhase::Preparing) == TransitionStyle::Cards);
    CHECK(TransitionBetween(GamePhase::Racing, GamePhase::Result) == TransitionStyle::None);
    CHECK(TransitionBetween(GamePhase::Betting, GamePhase::Betting) == TransitionStyle::None);
    CHECK(TransitionSeconds(TransitionStyle::None) == 0.0f);
    CHECK(TransitionSeconds(TransitionStyle::Chips) > TransitionSeconds(TransitionStyle::Cards));
}

void TestTransition()
{
    ScreenDirector d(GamePhase::Backstage);
    d.Update(DT, GamePhase::Backstage, false);
    CHECK(!d.Transitioning() && !d.InputBlocked() && !d.DisplayChanged());

    d.Update(DT, GamePhase::Betting, false);
    CHECK(d.Displayed() == GamePhase::Betting);
    CHECK(d.DisplayChanged() && d.TransitionStarted());
    CHECK(d.Style() == TransitionStyle::Cards);
    CHECK(d.Progress() == 0.0f);
    CHECK(d.InputBlocked());

    d.Update(DT, GamePhase::Betting, false);
    CHECK(!d.TransitionStarted() && !d.DisplayChanged()); // só no quadro da troca
    CHECK(d.Progress() > 0.0f && d.Progress() < 1.0f);
    Run(d, ScreenDirector::CARDS_SECONDS, GamePhase::Betting, false);
    CHECK(!d.Transitioning() && !d.InputBlocked());
    CHECK(d.Progress() == 0.0f);

    // Aposta feita: chuva de fichas até a arena
    d.Update(DT, GamePhase::Racing, false);
    CHECK(d.DisplayedScreen() == Screen::Arena && d.Style() == TransitionStyle::Chips);
    Run(d, ScreenDirector::CHIPS_SECONDS * 0.5f, GamePhase::Racing, false);
    CHECK(d.Transitioning() && std::abs(d.Progress() - 0.5f) < 0.05f);
    Run(d, ScreenDirector::CHIPS_SECONDS, GamePhase::Racing, false);
    CHECK(!d.Transitioning());

    // Fim da corrida: sem transição (a câmera de vitória faz o papel)
    d.Update(DT, GamePhase::Result, false);
    CHECK(d.Displayed() == GamePhase::Result && d.DisplayChanged() && !d.TransitionStarted());
    CHECK(!d.InputBlocked());
}

void TestLoadingHold()
{
    ScreenDirector d(GamePhase::Preparing);
    // Odds prontas, mas os rolos ainda giram: a tela segura
    d.Update(DT, GamePhase::Backstage, false);
    CHECK(d.Displayed() == GamePhase::Preparing && d.Holding() && d.InputBlocked());
    CHECK(!d.DisplayChanged());
    Run(d, 1.0f, GamePhase::Backstage, false);
    CHECK(d.Displayed() == GamePhase::Preparing);
    // Rolos assentaram: troca com cartas
    d.Update(DT, GamePhase::Backstage, true);
    CHECK(d.Displayed() == GamePhase::Backstage && d.Style() == TransitionStyle::Cards && !d.Holding());

    // Nunca segura para sempre (rolos travados por algum motivo)
    ScreenDirector stuck(GamePhase::Resolving);
    Run(stuck, ScreenDirector::MAX_HOLD + 0.1f, GamePhase::Racing, false);
    CHECK(stuck.Displayed() == GamePhase::Racing && stuck.Style() == TransitionStyle::Chips);

    // Fases que não são de carregamento não seguram
    ScreenDirector bet(GamePhase::Betting);
    bet.Update(DT, GamePhase::Resolving, false);
    CHECK(bet.Displayed() == GamePhase::Resolving && !bet.Holding());
}

void TestRestartAndRobustness()
{
    ScreenDirector d(GamePhase::Lobby);
    d.Update(DT, GamePhase::Handoff, false);
    Run(d, ScreenDirector::CARDS_SECONDS * 0.5f, GamePhase::Handoff, false);
    // Nova troca no meio da transição: recomeça (com nova captura da tela)
    d.Update(DT, GamePhase::Backstage, false);
    CHECK(d.TransitionStarted() && d.Progress() < 0.05f && d.Displayed() == GamePhase::Backstage);
    // dt inválido não avança nem quebra
    d.Update(NAN, GamePhase::Backstage, false);
    d.Update(-5.0f, GamePhase::Backstage, false);
    CHECK(d.Transitioning() && d.Progress() < 0.05f);
}

} // namespace

int main()
{
    TestMapping();
    TestTransition();
    TestLoadingHold();
    TestRestartAndRobustness();
    return TestSummary("ScreenDirectorTest");
}
