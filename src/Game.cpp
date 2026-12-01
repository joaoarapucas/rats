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

const Backstage& EmptyBackstage()
{
    static const Backstage empty;
    return empty;
}

const BetRecord& EmptyBet()
{
    static const BetRecord empty;
    return empty;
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

char PlayerNameChar(unsigned int cp)
{
    if (cp >= 'a' && cp <= 'z') return static_cast<char>(cp - 'a' + 'A');
    if ((cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == ' ' || cp == '-' || cp == '.')
        return static_cast<char>(cp);
    // Latin-1 acentuado (maiúsculas 0xC0-0xDD, minúsculas 0xE0-0xFF): tira o acento
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
    if (cp >= 0xC0 && cp <= 0xC5) return 'A';
    if (cp == 0xC7) return 'C';
    if (cp >= 0xC8 && cp <= 0xCB) return 'E';
    if (cp >= 0xCC && cp <= 0xCF) return 'I';
    if (cp == 0xD1) return 'N';
    if (cp >= 0xD2 && cp <= 0xD6) return 'O';
    if (cp >= 0xD9 && cp <= 0xDC) return 'U';
    if (cp == 0xDD || cp == 0xFF) return 'Y';
    return 0;
}

std::string CleanPlayerName(const std::string& name)
{
    std::string out;
    for (char raw : name) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (c >= 0x80) continue; // UTF-8 multibyte: só o TypeChar converte acentos
        const char ch = PlayerNameChar(c);
        if (ch == 0 || (ch == ' ' && (out.empty() || out.back() == ' '))) continue;
        out.push_back(ch);
    }
    if (out.size() > static_cast<std::size_t>(MAX_PLAYER_NAME)) out.resize(static_cast<std::size_t>(MAX_PLAYER_NAME));
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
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

int Game::GetCurrentPlayer() const
{
    const int n = season.PlayerCount();
    return (firstPlayer + turnIndex) % n;
}

const Backstage& Game::GetBackstage() const
{
    const std::size_t p = static_cast<std::size_t>(GetCurrentPlayer());
    return p < backstages.size() ? backstages[p] : EmptyBackstage();
}

const BetRecord& Game::GetBet() const
{
    const std::size_t p = static_cast<std::size_t>(GetCurrentPlayer());
    return p < bets.size() ? bets[p] : EmptyBet();
}

bool Game::WasRefilled() const
{
    const std::size_t p = static_cast<std::size_t>(GetCurrentPlayer());
    return p < refilled.size() && refilled[p];
}

void Game::RequestPlan()
{
    if (phase != GamePhase::Lobby) phase = GamePhase::Preparing;
    ++planGeneration;
    plan.reset();
    pendingPlan.reset();
    race.reset();
    roundStart.reset();
    backstages.clear();
    bets.clear();
    marketProbability.clear();
    message.clear();
}

void Game::CancelRound()
{
    if (roundStart) season = *roundStart;
    bets.clear();
}

void Game::ClampStake()
{
    const int maxStake = season.MaxStake(GetCurrentPlayer());
    stake = std::clamp(stake, maxStake > 0 ? 1 : 0, maxStake);
}

int Game::SponsorCost(int rat) const
{
    if (rat < 0 || rat >= static_cast<int>(marketProbability.size())) return 0;
    return season.SponsorCost(marketProbability[static_cast<std::size_t>(rat)]);
}

bool Game::ValidPlan(const RacePlan& candidate, int generation) const
{
    if (generation != planGeneration || candidate.cancelled) return false;
    const std::size_t n = static_cast<std::size_t>(baseConfig.ratCount);
    return candidate.speedFactors.size() == n && candidate.odds.odds.size() == n && candidate.odds.probability.size() == n;
}

bool Game::OnPlanReady(const RacePlan& newPlan, int generation)
{
    if (!ValidPlan(newPlan, generation)) return false;
    if (phase == GamePhase::Lobby) {
        if (pendingPlan) return false;
        pendingPlan = newPlan;
        return true;
    }
    if (phase != GamePhase::Preparing) return false;
    AcceptPlan(newPlan);
    return true;
}

void Game::AcceptPlan(const RacePlan& newPlan)
{
    plan = newPlan;
    pendingPlan.reset();
    const int players = season.PlayerCount();
    refilled.assign(static_cast<std::size_t>(players), false);
    for (int p = 0; p < players; ++p) refilled[static_cast<std::size_t>(p)] = season.RefillIfBroke(p);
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

    // A casa guarda os mesmos ratos para todos; cada jogador tem os próprios bastidores
    std::mt19937 rng(plan->raceSeed * 2654435761u + 0x5eedu);
    const std::vector<bool> guards = PickHouseGuards(marketProbability, rng);
    backstages.clear();
    for (int p = 0; p < players; ++p)
        backstages.emplace_back(guards, static_cast<std::uint32_t>(rng()), season.IsLastRace(), seasonConfig.maxActions);

    roundStart = season;
    bets.assign(static_cast<std::size_t>(players), BetRecord{});
    memory.resize(static_cast<std::size_t>(players));
    firstPlayer = (season.RaceNumber() - 1) % players;
    turnIndex = 0;
    BeginTurn();
}

void Game::BeginTurn()
{
    const TurnMemory& m = memory[static_cast<std::size_t>(GetCurrentPlayer())];
    selected = std::clamp(m.rat, 0, baseConfig.ratCount - 1);
    stake = m.stake;
    ClampStake();
    if (stake == 0 && season.MaxStake(GetCurrentPlayer()) > 0)
        stake = std::min(DEFAULT_STAKE, season.MaxStake(GetCurrentPlayer()));
    menuRow = 0;
    message.clear();
    phase = season.PlayerCount() > 1 ? GamePhase::Handoff : GamePhase::Backstage;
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
    const int player = GetCurrentPlayer();
    const int balance = season.GetWallet(player).balance;
    switch (entry.kind) {
    case MenuKind::Action: return GetBackstage().CanBuy(entry.action, selected, balance);
    case MenuKind::Sponsor: return season.CanSponsor(player, selected, SponsorCost(selected));
    case MenuKind::Train: return season.CanTrain(player, selected);
    case MenuKind::Loan: return season.Debt(player) > 0 ? season.CanRepay(player) : season.CanBorrow(player);
    case MenuKind::ToBetting: return "";
    }
    return "";
}

int Game::MenuCost(int row) const
{
    const auto& menu = BackstageMenu();
    if (row < 0 || row >= static_cast<int>(menu.size())) return 0;
    const MenuEntry& entry = menu[static_cast<std::size_t>(row)];
    const int debt = season.Debt(GetCurrentPlayer());
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).cost;
    case MenuKind::Sponsor: return SponsorCost(selected);
    case MenuKind::Train: return seasonConfig.trainCost;
    case MenuKind::Loan: return debt > 0 ? debt : 0;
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
    const int player = GetCurrentPlayer();
    const std::string who = UpperName(selected);
    switch (entry.kind) {
    case MenuKind::Action: {
        Backstage& backstage = backstages[static_cast<std::size_t>(player)];
        PurchaseResult r = backstage.Buy(entry.action, selected, season.GetWallet(player).balance, season.GetRoster());
        if (!r.accepted) {
            message = r.message;
            return false;
        }
        season.AddSpending(player, r.cost + r.fine);
        message = r.message;
        break;
    }
    case MenuKind::Sponsor: {
        const int cost = SponsorCost(selected);
        season.Sponsor(player, selected, cost);
        message = "PATROCINANDO " + who + " POR " + std::to_string(cost);
        break;
    }
    case MenuKind::Train:
        season.Train(player, selected);
        message = who + " TREINOU";
        break;
    case MenuKind::Loan:
        if (season.Debt(player) > 0) {
            season.Repay(player);
            message = "DIVIDA PAGA";
        } else {
            season.Borrow(player);
            message = "AGIOTA EMPRESTOU " + std::to_string(season.Debt(player));
        }
        break;
    case MenuKind::ToBetting: break;
    }
    ClampStake();
    return true;
}

bool Game::TypeChar(unsigned int codepoint)
{
    if (phase != GamePhase::Lobby) return false;
    if (static_cast<int>(lobbyNames.size()) >= MAX_PLAYERS) {
        message = "MAXIMO DE " + std::to_string(MAX_PLAYERS) + " JOGADORES";
        return false;
    }
    const char c = PlayerNameChar(codepoint);
    if (c == 0 || static_cast<int>(nameDraft.size()) >= MAX_PLAYER_NAME) return false;
    if (c == ' ' && (nameDraft.empty() || nameDraft.back() == ' ')) return false;
    nameDraft.push_back(c);
    message.clear();
    return true;
}

bool Game::StartSeason(const std::vector<std::string>& names)
{
    if (phase != GamePhase::Lobby) return false;
    std::vector<std::string> clean;
    for (const std::string& n : names) {
        std::string c = CleanPlayerName(n);
        if (c.empty()) return false;
        clean.push_back(std::move(c));
    }
    if (clean.empty() || static_cast<int>(clean.size()) > MAX_PLAYERS) return false;

    lobbyNames = clean;
    nameDraft.clear();
    message.clear();
    season.SetPlayers(clean);
    memory.assign(clean.size(), TurnMemory{});
    refilled.assign(clean.size(), false);
    bets.clear();
    firstPlayer = 0;
    turnIndex = 0;
    phase = GamePhase::Preparing;
    if (pendingPlan) {
        const RacePlan ready = *pendingPlan;
        AcceptPlan(ready);
    }
    return true;
}

bool Game::HandleLobby(GameInput input)
{
    switch (input) {
    case GameInput::Erase:
    case GameInput::Back:
        message.clear();
        if (!nameDraft.empty()) {
            nameDraft.pop_back();
            return true;
        }
        if (!lobbyNames.empty()) {
            lobbyNames.pop_back();
            return true;
        }
        return false;
    case GameInput::Confirm: {
        const std::string name = CleanPlayerName(nameDraft);
        if (!name.empty()) {
            if (static_cast<int>(lobbyNames.size()) >= MAX_PLAYERS) {
                message = "MAXIMO DE " + std::to_string(MAX_PLAYERS) + " JOGADORES";
                return false;
            }
            if (std::find(lobbyNames.begin(), lobbyNames.end(), name) != lobbyNames.end()) {
                message = "NOME REPETIDO";
                return false;
            }
            lobbyNames.push_back(name);
            nameDraft.clear();
            message.clear();
            return true;
        }
        if (!nameDraft.empty()) { // só espaços
            nameDraft.clear();
            return true;
        }
        if (lobbyNames.empty()) {
            message = "DIGITE UM NOME";
            return false;
        }
        return StartSeason(lobbyNames);
    }
    default: return false;
    }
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

bool Game::AnyBackstageEffect() const
{
    return std::any_of(backstages.begin(), backstages.end(), [](const Backstage& b) { return b.AnyEffect(); });
}

void Game::LaunchRace()
{
    if (AnyBackstageEffect() || season.AnyTrainedThisRace()) {
        std::vector<RaceEffects> all;
        for (const Backstage& b : backstages) all.push_back(b.Effects());
        resolveConfig = ApplyEffects(GetPlanConfig(), CombineEffects(all, baseConfig.ratCount), map,
                                     plan->raceSeed ^ 0x7a3u, durationWindow.min);
        ++resolveGeneration;
        phase = GamePhase::Resolving;
    } else {
        StartRace(plan->MakeRaceConfig(GetPlanConfig()), plan->predictionValid, plan->predictedWinner,
                  plan->predictedDuration);
    }
}

bool Game::HandleBetting(GameInput input)
{
    const int count = baseConfig.ratCount;
    switch (input) {
    case GameInput::SelectPrev: selected = (selected + count - 1) % count; return true;
    case GameInput::SelectNext: selected = (selected + 1) % count; return true;
    case GameInput::StakeDown: stake -= STAKE_STEP; ClampStake(); return true;
    case GameInput::StakeUp: stake += STAKE_STEP; ClampStake(); return true;
    case GameInput::StakeDownFine: stake -= 1; ClampStake(); return true;
    case GameInput::StakeUpFine: stake += 1; ClampStake(); return true;
    case GameInput::Back:
    case GameInput::Erase: phase = GamePhase::Backstage; message.clear(); return true;
    case GameInput::Confirm: {
        ClampStake();
        const int player = GetCurrentPlayer();
        if (stake > season.GetWallet(player).balance) return false;
        season.AddSpending(player, stake);
        BetRecord& bet = bets[static_cast<std::size_t>(player)];
        bet = BetRecord{};
        bet.rat = selected;
        bet.stake = stake;
        bet.odd = plan->odds.odds[static_cast<std::size_t>(selected)];
        bet.placed = true;
        TurnMemory& m = memory[static_cast<std::size_t>(player)];
        m.rat = selected;
        if (stake > 0) m.stake = stake;

        if (turnIndex + 1 < season.PlayerCount()) {
            ++turnIndex;
            BeginTurn();
        } else {
            LaunchRace();
        }
        return true;
    }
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
    case GamePhase::Lobby: return HandleLobby(input);

    case GamePhase::Preparing:
        if (input == GameInput::Replan) {
            RequestPlan();
            return true;
        }
        return false;

    case GamePhase::Handoff:
        if (input == GameInput::Confirm) {
            phase = GamePhase::Backstage;
            return true;
        }
        return false;

    case GamePhase::Backstage: return HandleBackstage(input);

    case GamePhase::Betting: return HandleBetting(input);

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
            // Nova temporada: elenco e mapas novos; os nomes ficam no Lobby
            ++seasonSeed;
            season = Season(seasonConfig, seasonSeed, lobbyNames);
            PickSeasonMapOrder();
            ApplyRaceMap();
            phase = GamePhase::Lobby;
            nameDraft.clear();
            firstPlayer = 0;
            turnIndex = 0;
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
    for (const Backstage& b : backstages)
        for (const std::string& line : b.News()) news.push_back(line);

    std::vector<RaceEffects> all;
    for (const Backstage& b : backstages) all.push_back(b.Effects());
    const RaceEffects fx = CombineEffects(all, baseConfig.ratCount);
    for (int i = 0; i < baseConfig.ratCount; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        // O sonífero é barrado pela guarda; só sai no jornal quem passou por ela
        const bool sleeperTried = std::any_of(backstages.begin(), backstages.end(), [&](const Backstage& b) {
            return b.Done(Action::Sleeper, i) && !b.IsHouseGuarded(i);
        });
        if (sleeperTried)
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

    const bool multi = season.PlayerCount() > 1;
    for (int p = 0; p < season.PlayerCount(); ++p) {
        const PlayerSettlement& ps = settlement.players[static_cast<std::size_t>(p)];
        const std::string& name = GetPlayerName(p);
        if (ps.sponsorPrize > 0)
            news.push_back(multi ? name + " PATROCINIO +" + std::to_string(ps.sponsorPrize)
                                 : "PATROCINIO RENDEU " + std::to_string(ps.sponsorPrize));
        if (ps.interest > 0)
            news.push_back(multi ? name + " JUROS +" + std::to_string(ps.interest)
                                 : "JUROS DO AGIOTA: +" + std::to_string(ps.interest));
    }
}

void Game::Update(float deltaTime)
{
    if (phase != GamePhase::Racing || !race) return;
    race->Update(deltaTime);
    if (race->GetPhase() != RacePhase::Finished) return;

    const int winner = race->GetWinner();
    std::vector<int> stakes, payouts;
    for (BetRecord& bet : bets) {
        bet.winner = winner;
        bet.payout = (bet.placed && bet.rat == winner && bet.stake > 0) ? Payout(bet.stake, bet.odd) : 0;
        stakes.push_back(bet.stake);
        payouts.push_back(bet.payout);
    }
    settlement = season.FinishRace(winner, stakes, payouts);
    BuildNews();

    if (predictionValid &&
        (race->GetWinner() != predictedWinner || std::fabs(race->GetElapsed() - predictedDuration) > 1e-3f))
        mismatch = true;

    roundStart.reset();
    phase = GamePhase::Result;
}
