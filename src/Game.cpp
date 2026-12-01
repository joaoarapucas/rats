#include "Game.h"

#include <algorithm>
#include <cmath>

Game::Game(const RaceConfig& config, const TileMap& tileMap, int startingBalance)
    : baseConfig(config), map(tileMap)
{
    wallet.startingBalance = std::max(1, startingBalance);
    wallet.balance = wallet.startingBalance;
    baseConfig.speedFactors.clear(); // os fatores vêm de cada plano
}

void Game::RequestPlan()
{
    phase = GamePhase::Preparing;
    ++planGeneration;
    plan.reset();
    race.reset();
}

void Game::ClampStake()
{
    stake = std::clamp(stake, 1, std::max(1, wallet.balance));
}

bool Game::OnPlanReady(const RacePlan& newPlan, int generation)
{
    if (phase != GamePhase::Preparing || generation != planGeneration || newPlan.cancelled) return false;
    if (static_cast<int>(newPlan.speedFactors.size()) != baseConfig.ratCount ||
        static_cast<int>(newPlan.odds.odds.size()) != baseConfig.ratCount)
        return false;

    plan = newPlan;
    race.emplace(plan->MakeRaceConfig(baseConfig), map); // ratos no spawn, contagem parada
    refilled = wallet.RefillIfBroke();
    ClampStake();
    selected = std::clamp(selected, 0, baseConfig.ratCount - 1);
    phase = GamePhase::Betting;
    return true;
}

bool Game::SetMap(const TileMap& newMap)
{
    if (phase == GamePhase::Racing) return false;
    map = newMap;
    RequestPlan();
    return true;
}

bool Game::AbortRace()
{
    if (phase != GamePhase::Racing) return false;
    wallet.balance += bet.stake;
    bet = BetRecord{};
    RequestPlan();
    return true;
}

bool Game::Handle(GameInput input)
{
    switch (phase) {
    case GamePhase::Preparing:
        if (input == GameInput::Replan) {
            RequestPlan();
            return true;
        }
        return false;

    case GamePhase::Betting: {
        const int count = baseConfig.ratCount;
        switch (input) {
        case GameInput::SelectPrev: selected = (selected + count - 1) % count; return true;
        case GameInput::SelectNext: selected = (selected + 1) % count; return true;
        case GameInput::StakeDown: stake -= STAKE_STEP; ClampStake(); return true;
        case GameInput::StakeUp: stake += STAKE_STEP; ClampStake(); return true;
        case GameInput::StakeDownFine: stake -= 1; ClampStake(); return true;
        case GameInput::StakeUpFine: stake += 1; ClampStake(); return true;
        case GameInput::Replan: RequestPlan(); return true;
        case GameInput::Confirm:
            ClampStake();
            if (stake > wallet.balance) return false; // só acontece com saldo 0, que já foi recarregado
            wallet.balance -= stake;
            bet = BetRecord{};
            bet.rat = selected;
            bet.stake = stake;
            bet.odd = plan->odds.odds[static_cast<std::size_t>(selected)];
            mismatch = false;
            phase = GamePhase::Racing;
            return true;
        default: return false;
        }
    }

    case GamePhase::Racing:
        if (input == GameInput::SkipCountdown && race && race->GetPhase() == RacePhase::Countdown) {
            race->StartNow();
            return true;
        }
        return false;

    case GamePhase::Result:
        if (input == GameInput::Confirm || input == GameInput::Replan) {
            RequestPlan();
            return true;
        }
        return false;
    }
    return false;
}

void Game::Update(float deltaTime)
{
    if (phase != GamePhase::Racing || !race) return;
    race->Update(deltaTime);
    if (race->GetPhase() != RacePhase::Finished) return;

    bet.winner = race->GetWinner();
    bet.payout = (bet.winner == bet.rat) ? Payout(bet.stake, bet.odd) : 0;
    wallet.balance += bet.payout;

    if (plan->predictionValid &&
        (race->GetWinner() != plan->predictedWinner || std::fabs(race->GetElapsed() - plan->predictedDuration) > 1e-3f))
        mismatch = true;

    phase = GamePhase::Result;
}
