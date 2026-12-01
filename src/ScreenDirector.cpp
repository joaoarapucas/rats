#include "ScreenDirector.h"

#include <algorithm>
#include <cmath>

Screen ScreenOf(GamePhase phase)
{
    return phase == GamePhase::Racing || phase == GamePhase::Result ? Screen::Arena : Screen::Table;
}

bool IsLoadingPhase(GamePhase phase)
{
    return phase == GamePhase::Preparing || phase == GamePhase::Resolving;
}

TransitionStyle TransitionBetween(GamePhase from, GamePhase to)
{
    if (from == to) return TransitionStyle::None;
    if (ScreenOf(from) != ScreenOf(to)) return TransitionStyle::Chips;
    return ScreenOf(to) == Screen::Table ? TransitionStyle::Cards : TransitionStyle::None;
}

float TransitionSeconds(TransitionStyle style)
{
    switch (style) {
    case TransitionStyle::Chips: return ScreenDirector::CHIPS_SECONDS;
    case TransitionStyle::Cards: return ScreenDirector::CARDS_SECONDS;
    case TransitionStyle::None: break;
    }
    return 0.0f;
}

float ScreenDirector::Progress() const
{
    if (!Transitioning()) return 0.0f;
    return std::clamp(elapsed / TransitionSeconds(style), 0.0f, 1.0f);
}

void ScreenDirector::Update(float dt, GamePhase actual, bool loadingSettled)
{
    changed = started = false;
    if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;

    if (Transitioning()) {
        elapsed += dt;
        if (elapsed >= TransitionSeconds(style)) {
            style = TransitionStyle::None;
            elapsed = 0.0f;
        }
    }

    if (actual == displayed) {
        holding = false;
        held = 0.0f;
        return;
    }

    // Segura a tela de carregamento até o jackpot assentar
    if (IsLoadingPhase(displayed) && !loadingSettled && held < MAX_HOLD) {
        holding = true;
        held += dt;
        return;
    }

    const TransitionStyle next = TransitionBetween(displayed, actual);
    displayed = actual;
    changed = true;
    holding = false;
    held = 0.0f;
    if (next != TransitionStyle::None) {
        style = next;
        elapsed = 0.0f;
        started = true;
    }
}
