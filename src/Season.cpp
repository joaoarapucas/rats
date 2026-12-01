#include "Season.h"

#include <algorithm>
#include <cmath>

Season::Season(const SeasonConfig& cfg, std::uint32_t seasonSeed) : config(cfg), seed(seasonSeed)
{
    config.races = std::max(1, config.races);
    config.ratCount = std::clamp(config.ratCount, 1, MAX_RATS);
    config.startingBalance = std::max(1, config.startingBalance);
    if (config.betCaps.empty()) config.betCaps = {0};
    roster = GenerateRoster(config.ratCount, seed);
    wallet.startingBalance = config.startingBalance;
    wallet.balance = config.startingBalance;
}

int Season::BetCap() const
{
    const int i = std::min(raceIndex, static_cast<int>(config.betCaps.size()) - 1);
    return std::max(0, config.betCaps[static_cast<std::size_t>(std::max(0, i))]);
}

int Season::MaxStake() const
{
    const int cap = BetCap();
    const int balance = std::max(0, wallet.balance);
    return cap > 0 ? std::min(cap, balance) : balance;
}

void Season::ApplyPreseason(const std::vector<int>& winners)
{
    if (preseasonDone) return;
    preseasonDone = true;
    for (RosterRat& rat : roster) rat.races += static_cast<int>(winners.size());
    for (int w : winners)
        if (w >= 0 && w < static_cast<int>(roster.size())) ++roster[static_cast<std::size_t>(w)].wins;
}

std::vector<float> Season::MarketProbabilities(const std::vector<float>& simulated) const
{
    std::vector<int> wins;
    int races = 0;
    for (const RosterRat& rat : roster) {
        wins.push_back(rat.wins);
        races = std::max(races, rat.races);
    }
    return BlendProbabilities(simulated, HistoryProbabilities(wins, races), config.marketWeight);
}

int Season::SponsorCount() const
{
    return static_cast<int>(std::count_if(roster.begin(), roster.end(), [](const RosterRat& r) { return r.sponsored; }));
}

int Season::SponsorCost(float marketProbability) const
{
    if (!std::isfinite(marketProbability)) marketProbability = 0.0f;
    const float raw = static_cast<float>(config.sponsorBase) +
                      static_cast<float>(config.sponsorScale) * std::clamp(marketProbability, 0.0f, 1.0f);
    return static_cast<int>(std::lround(raw / 5.0f)) * 5; // múltiplos de 5
}

std::string Season::CanSponsor(int rat, int cost) const
{
    if (rat < 0 || rat >= static_cast<int>(roster.size())) return "RATO INVALIDO";
    if (roster[static_cast<std::size_t>(rat)].sponsored) return "JA PATROCINADO";
    if (SponsorCount() >= config.maxSponsors) return "LIMITE DE PATROCINIOS";
    if (wallet.balance < cost) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Sponsor(int rat, int cost)
{
    if (!CanSponsor(rat, cost).empty()) return false;
    wallet.balance -= cost;
    roster[static_cast<std::size_t>(rat)].sponsored = true;
    return true;
}

std::string Season::CanTrain(int rat) const
{
    if (rat < 0 || rat >= static_cast<int>(roster.size())) return "RATO INVALIDO";
    const RosterRat& r = roster[static_cast<std::size_t>(rat)];
    if (!r.sponsored) return "SO PATROCINADOS TREINAM";
    if (r.trainedThisRace) return "JA TREINOU NESTA CORRIDA";
    if (wallet.balance < config.trainCost) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Train(int rat)
{
    if (!CanTrain(rat).empty()) return false;
    wallet.balance -= config.trainCost;
    RosterRat& r = roster[static_cast<std::size_t>(rat)];
    r.speedMod *= config.trainGain;
    r.trainedThisRace = true;
    return true;
}

bool Season::AnyTrainedThisRace() const
{
    return std::any_of(roster.begin(), roster.end(), [](const RosterRat& r) { return r.trainedThisRace; });
}

int Season::LoanAmount() const
{
    const int cap = BetCap();
    return cap > 0 ? std::min(cap, config.loanMax) : config.loanMax;
}

std::string Season::CanBorrow() const
{
    if (debt > 0) return "PAGUE A DIVIDA ANTES";
    if (LoanAmount() <= 0) return "SEM EMPRESTIMO";
    return "";
}

bool Season::Borrow()
{
    if (!CanBorrow().empty()) return false;
    debt = LoanAmount();
    wallet.balance += debt;
    return true;
}

std::string Season::CanRepay() const
{
    if (debt <= 0) return "SEM DIVIDA";
    if (wallet.balance < debt) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Repay()
{
    if (!CanRepay().empty()) return false;
    wallet.balance -= debt;
    debt = 0;
    return true;
}

RaceSettlement Season::FinishRace(int winner, int stake, int betPayout)
{
    RaceSettlement s;
    s.winner = winner;
    s.betPayout = std::max(0, betPayout);
    wallet.balance += s.betPayout;

    const int net = s.betPayout - std::max(0, stake);
    if (net > biggestWin) biggestWin = net;
    if (-net > biggestLoss) biggestLoss = -net;

    for (std::size_t i = 0; i < roster.size(); ++i) {
        RosterRat& r = roster[i];
        ++r.races;
        if (static_cast<int>(i) == winner) {
            ++r.wins;
            if (r.sponsored) s.sponsorPrize += config.sponsorPrize;
        }
        if (r.sponsored && !r.trainedThisRace) r.speedMod *= config.idleDecay;
        r.trainedThisRace = false;
    }
    wallet.balance += s.sponsorPrize;
    sponsorIncome += s.sponsorPrize;

    if (debt > 0) {
        const int newDebt = static_cast<int>(std::ceil(static_cast<double>(debt) * (1.0 + config.loanRate) - 1e-9));
        s.interest = newDebt - debt;
        debt = newDebt;
    }
    ++raceIndex;
    return s;
}

bool Season::RefillIfBroke()
{
    if (!wallet.RefillIfBroke()) return false;
    wentBroke = true;
    return true;
}
