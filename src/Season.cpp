#include "Season.h"

#include <algorithm>
#include <cmath>
#include <numeric>

int PlayerAccount::SponsorCount() const
{
    return static_cast<int>(std::count(sponsored.begin(), sponsored.end(), true));
}

Season::Season(const SeasonConfig& cfg, std::uint32_t seasonSeed, const std::vector<std::string>& playerNames)
    : config(cfg), seed(seasonSeed)
{
    config.races = std::max(1, config.races);
    config.ratCount = std::clamp(config.ratCount, 1, MAX_RATS);
    config.startingBalance = std::max(1, config.startingBalance);
    if (config.betCaps.empty()) config.betCaps = {0};
    roster = GenerateRoster(config.ratCount, seed);
    SetPlayers(playerNames.empty() ? std::vector<std::string>{"JOGADOR"} : playerNames);
}

void Season::SetPlayers(const std::vector<std::string>& names)
{
    const std::size_t count = std::clamp<std::size_t>(names.size(), 1, MAX_PLAYERS);
    players.assign(count, PlayerAccount{});
    for (std::size_t p = 0; p < count; ++p) {
        PlayerAccount& a = players[p];
        a.name = p < names.size() ? names[p] : std::string();
        if (a.name.empty()) a.name = "JOGADOR " + std::to_string(p + 1);
        a.wallet.startingBalance = config.startingBalance;
        a.wallet.balance = config.startingBalance;
        a.sponsored.assign(roster.size(), false);
    }
}

PlayerAccount& Season::Account(int player)
{
    return players[static_cast<std::size_t>(std::clamp(player, 0, PlayerCount() - 1))];
}

const PlayerAccount& Season::GetPlayer(int player) const
{
    return players[static_cast<std::size_t>(std::clamp(player, 0, PlayerCount() - 1))];
}

std::vector<int> Season::Ranking() const
{
    std::vector<int> order(players.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return Score(a) > Score(b); });
    return order;
}

Wallet& Season::GetWallet(int player) { return Account(player).wallet; }
const Wallet& Season::GetWallet(int player) const { return GetPlayer(player).wallet; }
int Season::Debt(int player) const { return IsValidPlayer(player) ? GetPlayer(player).debt : 0; }
int Season::Score(int player) const { return IsValidPlayer(player) ? GetPlayer(player).Score() : 0; }

void Season::AddSpending(int player, int amount)
{
    if (IsValidPlayer(player)) Account(player).wallet.balance -= amount;
}

int Season::BetCap() const
{
    const int i = std::min(raceIndex, static_cast<int>(config.betCaps.size()) - 1);
    return std::max(0, config.betCaps[static_cast<std::size_t>(std::max(0, i))]);
}

int Season::MaxStake(int player) const
{
    if (!IsValidPlayer(player)) return 0;
    const int cap = BetCap();
    const int balance = std::max(0, GetWallet(player).balance);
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

int Season::SponsorCount(int player) const
{
    return IsValidPlayer(player) ? GetPlayer(player).SponsorCount() : 0;
}

bool Season::IsSponsoredBy(int player, int rat) const
{
    if (!IsValidPlayer(player) || rat < 0 || rat >= static_cast<int>(roster.size())) return false;
    return GetPlayer(player).sponsored[static_cast<std::size_t>(rat)];
}

bool Season::IsSponsored(int rat) const
{
    for (int p = 0; p < PlayerCount(); ++p)
        if (IsSponsoredBy(p, rat)) return true;
    return false;
}

int Season::SponsorCost(float marketProbability) const
{
    if (!std::isfinite(marketProbability)) marketProbability = 0.0f;
    const float raw = static_cast<float>(config.sponsorBase) +
                      static_cast<float>(config.sponsorScale) * std::clamp(marketProbability, 0.0f, 1.0f);
    return static_cast<int>(std::lround(raw / 5.0f)) * 5; // múltiplos de 5
}

std::string Season::CanSponsor(int player, int rat, int cost) const
{
    if (!IsValidPlayer(player)) return "JOGADOR INVALIDO";
    if (rat < 0 || rat >= static_cast<int>(roster.size())) return "RATO INVALIDO";
    if (IsSponsoredBy(player, rat)) return "JA PATROCINADO";
    if (SponsorCount(player) >= config.maxSponsors) return "LIMITE DE PATROCINIOS";
    if (GetWallet(player).balance < cost) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Sponsor(int player, int rat, int cost)
{
    if (!CanSponsor(player, rat, cost).empty()) return false;
    PlayerAccount& a = Account(player);
    a.wallet.balance -= cost;
    a.sponsored[static_cast<std::size_t>(rat)] = true;
    return true;
}

std::string Season::CanTrain(int player, int rat) const
{
    if (!IsValidPlayer(player)) return "JOGADOR INVALIDO";
    if (rat < 0 || rat >= static_cast<int>(roster.size())) return "RATO INVALIDO";
    if (!IsSponsoredBy(player, rat)) return "SO PATROCINADOS TREINAM";
    if (roster[static_cast<std::size_t>(rat)].trainedThisRace) return "JA TREINOU NESTA CORRIDA";
    if (GetWallet(player).balance < config.trainCost) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Train(int player, int rat)
{
    if (!CanTrain(player, rat).empty()) return false;
    Account(player).wallet.balance -= config.trainCost;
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

std::string Season::CanBorrow(int player) const
{
    if (!IsValidPlayer(player)) return "JOGADOR INVALIDO";
    if (Debt(player) > 0) return "PAGUE A DIVIDA ANTES";
    if (LoanAmount() <= 0) return "SEM EMPRESTIMO";
    return "";
}

bool Season::Borrow(int player)
{
    if (!CanBorrow(player).empty()) return false;
    PlayerAccount& a = Account(player);
    a.debt = LoanAmount();
    a.wallet.balance += a.debt;
    return true;
}

std::string Season::CanRepay(int player) const
{
    if (!IsValidPlayer(player)) return "JOGADOR INVALIDO";
    if (Debt(player) <= 0) return "SEM DIVIDA";
    if (GetWallet(player).balance < Debt(player)) return "SALDO INSUFICIENTE";
    return "";
}

bool Season::Repay(int player)
{
    if (!CanRepay(player).empty()) return false;
    PlayerAccount& a = Account(player);
    a.wallet.balance -= a.debt;
    a.debt = 0;
    return true;
}

RaceSettlement Season::FinishRace(int winner, const std::vector<int>& stakes, const std::vector<int>& payouts)
{
    RaceSettlement s;
    s.winner = winner;
    s.players.assign(players.size(), PlayerSettlement{});
    const auto at = [](const std::vector<int>& v, std::size_t i) { return i < v.size() ? std::max(0, v[i]) : 0; };

    for (std::size_t p = 0; p < players.size(); ++p) {
        PlayerAccount& a = players[p];
        PlayerSettlement& ps = s.players[p];
        ps.betPayout = at(payouts, p);
        a.wallet.balance += ps.betPayout;
        const int net = ps.betPayout - at(stakes, p);
        a.biggestWin = std::max(a.biggestWin, net);
        a.biggestLoss = std::max(a.biggestLoss, -net);
    }

    for (std::size_t i = 0; i < roster.size(); ++i) {
        RosterRat& r = roster[i];
        const int rat = static_cast<int>(i);
        ++r.races;
        if (rat == winner) {
            ++r.wins;
            for (std::size_t p = 0; p < players.size(); ++p)
                if (players[p].sponsored[i]) s.players[p].sponsorPrize += config.sponsorPrize;
        }
        if (IsSponsored(rat) && !r.trainedThisRace) r.speedMod *= config.idleDecay;
        r.trainedThisRace = false;
    }

    for (std::size_t p = 0; p < players.size(); ++p) {
        PlayerAccount& a = players[p];
        PlayerSettlement& ps = s.players[p];
        a.wallet.balance += ps.sponsorPrize;
        a.sponsorIncome += ps.sponsorPrize;
        if (a.debt > 0) {
            const int newDebt = static_cast<int>(std::ceil(static_cast<double>(a.debt) * (1.0 + config.loanRate) - 1e-9));
            ps.interest = newDebt - a.debt;
            a.debt = newDebt;
        }
    }
    ++raceIndex;
    return s;
}

bool Season::RefillIfBroke(int player)
{
    if (!IsValidPlayer(player)) return false;
    PlayerAccount& a = Account(player);
    if (!a.wallet.RefillIfBroke()) return false;
    a.wentBroke = true;
    return true;
}
