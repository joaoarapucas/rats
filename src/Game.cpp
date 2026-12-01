#include "Game.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "MapCatalog.h"

namespace {

std::string UpperName(int rat)
{
    std::string s = RatColorName(rat);
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

SeasonConfig DefaultSeason(int startingBalance)
{
    SeasonConfig cfg;
    cfg.startingBalance = startingBalance;
    return cfg;
}

} // namespace

const std::vector<MenuEntry>& BackstageMenu()
{
    static const std::vector<MenuEntry> menu = {
        {MenuKind::Action, Action::Dossier},  {MenuKind::Action, Action::Steroids},
        {MenuKind::Action, Action::Fatten},   {MenuKind::Action, Action::Shrink},
        {MenuKind::Action, Action::BadCheese}, {MenuKind::Action, Action::Trip},
        {MenuKind::Action, Action::Trap},     {MenuKind::Action, Action::Sleeper},
        {MenuKind::Sponsor, Action::Dossier}, {MenuKind::Train, Action::Dossier},
        {MenuKind::Loan, Action::Dossier},    {MenuKind::ToBetting, Action::Dossier},
    };
    return menu;
}

Game::Game(const RaceConfig& config, const TileMap& tileMap, const SeasonConfig& seasonCfg, std::uint32_t seed)
    : baseConfig(config), map(tileMap), seasonConfig(seasonCfg), seasonSeed(seed)
{
    baseConfig.speedFactors.clear(); // os atributos vêm do elenco
    baseConfig.traits.clear();
    baseConfig.traps.clear();
    seasonConfig.ratCount = baseConfig.ratCount;
    season = Season(seasonConfig, seasonSeed);
    if (map.hasDuration) durationWindow = map.duration;
}

Game::Game(const RaceConfig& config, const TileMap& tileMap, int startingBalance)
    : Game(config, tileMap, DefaultSeason(std::max(1, startingBalance)), 1u)
{
}

RaceConfig Game::GetPlanConfig() const
{
    return RosterConfig(baseConfig, season.GetRoster(), map);
}

void Game::RequestPlan()
{
    phase = GamePhase::Preparing;
    ++planGeneration;
    plan.reset();
    race.reset();
    roundStart.reset();
    backstage = Backstage();
    marketProbability.clear();
    message.clear();
}

void Game::CancelRound()
{
    if (roundStart) season = *roundStart;
    bet = BetRecord{};
}

void Game::ClampStake()
{
    const int maxStake = season.MaxStake();
    stake = std::clamp(stake, maxStake > 0 ? 1 : 0, maxStake);
}

int Game::SponsorCost(int rat) const
{
    if (rat < 0 || rat >= static_cast<int>(marketProbability.size())) return 0;
    return season.SponsorCost(marketProbability[static_cast<std::size_t>(rat)]);
}

bool Game::OnPlanReady(const RacePlan& newPlan, int generation)
{
    if (phase != GamePhase::Preparing || generation != planGeneration || newPlan.cancelled) return false;
    const std::size_t n = static_cast<std::size_t>(baseConfig.ratCount);
    if (newPlan.speedFactors.size() != n || newPlan.odds.odds.size() != n || newPlan.odds.probability.size() != n)
        return false;

    plan = newPlan;
    refilled = season.RefillIfBroke();
    if (!season.PreseasonDone()) {
        const int count = std::min(seasonConfig.preseasonRaces, static_cast<int>(plan->acceptedWinners.size()));
        season.ApplyPreseason(std::vector<int>(plan->acceptedWinners.begin(), plan->acceptedWinners.begin() + count));
    }

    // Odds travadas: mistura da simulação com o histórico público
    marketProbability = season.MarketProbabilities(plan->odds.probability);
    OddsTable market = OddsFromProbabilities(marketProbability, seasonConfig.houseEdge);
    market.wins = plan->odds.wins;
    market.samples = plan->odds.samples;
    plan->odds = market;

    RaceConfig preview = plan->MakeRaceConfig(GetPlanConfig());
    race.emplace(preview, map); // ratos no spawn, contagem parada

    std::mt19937 rng(plan->raceSeed * 2654435761u + 0x5eedu);
    std::vector<bool> guards = PickHouseGuards(marketProbability, rng);
    backstage = Backstage(guards, static_cast<std::uint32_t>(rng()), season.IsLastRace(), seasonConfig.maxActions);

    roundStart = season;
    ClampStake();
    if (stake == 0 && season.MaxStake() > 0) stake = std::min(DEFAULT_STAKE, season.MaxStake());
    selected = std::clamp(selected, 0, baseConfig.ratCount - 1);
    menuRow = 0;
    message.clear();
    phase = GamePhase::Backstage;
    return true;
}

void Game::ChangeMap(const TileMap& newMap)
{
    map = newMap;
    durationWindow = map.hasDuration ? map.duration : DurationWindow{};
    ++mapVersion;
}

bool Game::SetMap(const TileMap& newMap)
{
    if (phase == GamePhase::Racing) return false;
    CancelRound();
    ChangeMap(newMap);
    RequestPlan();
    return true;
}

void Game::PickSeasonMapOrder()
{
    std::vector<MapDifficulty> difficulties;
    for (const TileMap& m : mapPool) difficulties.push_back(m.difficulty);
    seasonMaps = PickSeasonMaps(difficulties, season.TotalRaces(), seasonSeed * 2246822519u + 0x3a9u);
}

void Game::ApplyRaceMap()
{
    if (seasonMaps.empty()) return;
    const int race = std::clamp(season.RaceNumber() - 1, 0, static_cast<int>(seasonMaps.size()) - 1);
    ChangeMap(mapPool[static_cast<std::size_t>(seasonMaps[static_cast<std::size_t>(race)])]);
}

void Game::SetMapPool(const std::vector<TileMap>& pool)
{
    mapPool = pool;
    PickSeasonMapOrder();
    if (phase == GamePhase::Racing || seasonMaps.empty()) return;
    CancelRound();
    ApplyRaceMap();
    RequestPlan();
}

bool Game::AbortRace()
{
    if (phase != GamePhase::Racing && phase != GamePhase::Resolving) return false;
    CancelRound();
    RequestPlan();
    return true;
}

std::string Game::MenuBlockReason(int row) const
{
    const auto& menu = BackstageMenu();
    if (phase != GamePhase::Backstage || row < 0 || row >= static_cast<int>(menu.size())) return "INDISPONIVEL";
    const MenuEntry& entry = menu[static_cast<std::size_t>(row)];
    const int balance = season.GetWallet().balance;
    switch (entry.kind) {
    case MenuKind::Action: return backstage.CanBuy(entry.action, selected, balance);
    case MenuKind::Sponsor: return season.CanSponsor(selected, SponsorCost(selected));
    case MenuKind::Train: return season.CanTrain(selected);
    case MenuKind::Loan: return season.Debt() > 0 ? season.CanRepay() : season.CanBorrow();
    case MenuKind::ToBetting: return "";
    }
    return "";
}

int Game::MenuCost(int row) const
{
    const auto& menu = BackstageMenu();
    if (row < 0 || row >= static_cast<int>(menu.size())) return 0;
    const MenuEntry& entry = menu[static_cast<std::size_t>(row)];
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).cost;
    case MenuKind::Sponsor: return SponsorCost(selected);
    case MenuKind::Train: return seasonConfig.trainCost;
    case MenuKind::Loan: return season.Debt() > 0 ? season.Debt() : 0;
    case MenuKind::ToBetting: return 0;
    }
    return 0;
}

bool Game::RunMenuItem()
{
    const MenuEntry& entry = BackstageMenu()[static_cast<std::size_t>(menuRow)];
    if (entry.kind == MenuKind::ToBetting) {
        ClampStake();
        message.clear();
        phase = GamePhase::Betting;
        return true;
    }
    const std::string reason = MenuBlockReason(menuRow);
    if (!reason.empty()) {
        message = reason;
        return false;
    }
    const std::string who = UpperName(selected);
    switch (entry.kind) {
    case MenuKind::Action: {
        PurchaseResult r = backstage.Buy(entry.action, selected, season.GetWallet().balance, season.GetRoster());
        if (!r.accepted) {
            message = r.message;
            return false;
        }
        season.AddSpending(r.cost + r.fine);
        message = r.message;
        break;
    }
    case MenuKind::Sponsor: {
        const int cost = SponsorCost(selected);
        season.Sponsor(selected, cost);
        message = "PATROCINANDO " + who + " POR " + std::to_string(cost);
        break;
    }
    case MenuKind::Train:
        season.Train(selected);
        message = who + " TREINOU";
        break;
    case MenuKind::Loan:
        if (season.Debt() > 0) {
            season.Repay();
            message = "DIVIDA PAGA";
        } else {
            season.Borrow();
            message = "AGIOTA EMPRESTOU " + std::to_string(season.Debt());
        }
        break;
    case MenuKind::ToBetting: break;
    }
    ClampStake();
    return true;
}

bool Game::HandleBackstage(GameInput input)
{
    const int rows = static_cast<int>(BackstageMenu().size());
    const int count = baseConfig.ratCount;
    switch (input) {
    case GameInput::SelectPrev: menuRow = (menuRow + rows - 1) % rows; message.clear(); return true;
    case GameInput::SelectNext: menuRow = (menuRow + 1) % rows; message.clear(); return true;
    case GameInput::StakeDown:
    case GameInput::StakeDownFine: selected = (selected + count - 1) % count; message.clear(); return true;
    case GameInput::StakeUp:
    case GameInput::StakeUpFine: selected = (selected + 1) % count; message.clear(); return true;
    case GameInput::Confirm: return RunMenuItem();
    default: return false;
    }
}

void Game::StartRace(const RaceConfig& config, bool valid, int winner, float duration)
{
    race.emplace(config, map);
    predictionValid = valid;
    predictedWinner = winner;
    predictedDuration = duration;
    mismatch = false;
    phase = GamePhase::Racing;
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

    case GamePhase::Backstage: return HandleBackstage(input);

    case GamePhase::Betting: {
        const int count = baseConfig.ratCount;
        switch (input) {
        case GameInput::SelectPrev: selected = (selected + count - 1) % count; return true;
        case GameInput::SelectNext: selected = (selected + 1) % count; return true;
        case GameInput::StakeDown: stake -= STAKE_STEP; ClampStake(); return true;
        case GameInput::StakeUp: stake += STAKE_STEP; ClampStake(); return true;
        case GameInput::StakeDownFine: stake -= 1; ClampStake(); return true;
        case GameInput::StakeUpFine: stake += 1; ClampStake(); return true;
        case GameInput::Back: phase = GamePhase::Backstage; message.clear(); return true;
        case GameInput::Confirm: {
            ClampStake();
            if (stake > season.GetWallet().balance) return false;
            season.AddSpending(stake);
            bet = BetRecord{};
            bet.rat = selected;
            bet.stake = stake;
            bet.odd = plan->odds.odds[static_cast<std::size_t>(selected)];
            if (backstage.AnyEffect() || season.AnyTrainedThisRace()) {
                resolveConfig = ApplyEffects(GetPlanConfig(), backstage.Effects(), map, plan->raceSeed ^ 0x7a3u,
                                             durationWindow.min);
                ++resolveGeneration;
                phase = GamePhase::Resolving;
            } else {
                StartRace(plan->MakeRaceConfig(GetPlanConfig()), plan->predictionValid, plan->predictedWinner,
                          plan->predictedDuration);
            }
            return true;
        }
        default: return false;
        }
    }

    case GamePhase::Resolving: return false;

    case GamePhase::Racing:
        if (input == GameInput::SkipCountdown && race && race->GetPhase() == RacePhase::Countdown) {
            race->StartNow();
            return true;
        }
        return false;

    case GamePhase::Result:
        if (input == GameInput::Confirm || input == GameInput::Replan) {
            if (season.IsOver()) {
                phase = GamePhase::SeasonOver;
            } else {
                ApplyRaceMap();
                RequestPlan();
            }
            return true;
        }
        return false;

    case GamePhase::SeasonOver:
        if (input == GameInput::Confirm) {
            ++seasonSeed;
            season = Season(seasonConfig, seasonSeed);
            stake = DEFAULT_STAKE;
            PickSeasonMapOrder();
            ApplyRaceMap();
            RequestPlan();
            return true;
        }
        return false;
    }
    return false;
}

bool Game::OnRaceResolved(const SeedSearchResult& result, int generation)
{
    if (phase != GamePhase::Resolving || generation != resolveGeneration) return false;
    RaceConfig cfg = resolveConfig;
    cfg.seed = result.seed;
    StartRace(cfg, result.finished, result.winner, result.duration);
    return true;
}

void Game::BuildNews()
{
    news.clear();
    for (const std::string& line : backstage.News()) news.push_back(line);
    const RaceEffects& fx = backstage.Effects();
    for (int i = 0; i < backstage.RatCount(); ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        if (backstage.Done(Action::Sleeper, i) && !backstage.KnownGuarded(i))
            news.push_back(fx.sleeper[k] ? "SONIFERO: " + UpperName(i) + " COCHILOU" : "SONIFERO EM " + UpperName(i) + " FALHOU");
        if (fx.traps[k] > 0 && race) {
            int armed = 0;
            for (const Trap& t : race->GetTraps()) armed += t.rat == i ? 1 : 0;
            const int placed = static_cast<int>(std::count_if(race->GetConfig().traps.begin(), race->GetConfig().traps.end(),
                                                              [&](const Trap& t) { return t.rat == i; }));
            if (placed > armed) news.push_back("RATOEIRA PEGOU " + UpperName(i));
            else news.push_back("RATOEIRA ESCAPOU: " + UpperName(i));
        }
    }
    if (settlement.sponsorPrize > 0) news.push_back("PATROCINIO RENDEU " + std::to_string(settlement.sponsorPrize));
    if (settlement.interest > 0) news.push_back("JUROS DO AGIOTA: +" + std::to_string(settlement.interest));
}

void Game::Update(float deltaTime)
{
    if (phase != GamePhase::Racing || !race) return;
    race->Update(deltaTime);
    if (race->GetPhase() != RacePhase::Finished) return;

    bet.winner = race->GetWinner();
    bet.payout = (bet.winner == bet.rat && bet.stake > 0) ? Payout(bet.stake, bet.odd) : 0;
    settlement = season.FinishRace(bet.winner, bet.stake, bet.payout);
    BuildNews();

    if (predictionValid &&
        (race->GetWinner() != predictedWinner || std::fabs(race->GetElapsed() - predictedDuration) > 1e-3f))
        mismatch = true;

    roundStart.reset();
    phase = GamePhase::Result;
}
