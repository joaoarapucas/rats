// Testes do fluxo do jogo: temporada, bastidores e aposta.
#include <cmath>
#include <cstdio>
#include <string>

#include "Game.h"
#include "SeedFinder.h"
#include "TestCheck.h"

namespace {

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

// Plano montado à mão (rápido e com vencedor conhecido) para o elenco atual do
// jogo: probabilidades simuladas iguais e histórico de pré-temporada fixo.
RacePlan MakePlan(const Game& game, std::uint32_t seed)
{
    const RaceConfig cfg = game.GetPlanConfig();
    const std::size_t n = static_cast<std::size_t>(cfg.ratCount);
    RacePlan plan;
    plan.speedFactors = cfg.speedFactors;
    plan.odds.wins.assign(n, 0);
    plan.odds.probability.assign(n, 1.0f / static_cast<float>(n));
    plan.odds.odds.assign(n, 5.0f);
    plan.acceptedWinners = {0, 0, 0, 1, 2, 0, 1, 3, 0, 0, 5, 5};
    plan.raceSeed = seed;
    SimulationResult sim = SimulateRace(plan.MakeRaceConfig(cfg), game.GetMap(), seed, 3600.0f);
    plan.predictionValid = sim.finished;
    plan.predictedDuration = sim.duration;
    plan.predictedWinner = sim.winner;
    plan.inWindow = true;
    return plan;
}

void RunRace(Game& game)
{
    for (int i = 0; i < 1000000 && game.GetPhase() == GamePhase::Racing; ++i) game.Update(0.05f);
}

RaceConfig BaseConfig()
{
    RaceConfig c;
    c.countdown = 1.0f;
    return c;
}

int RowOf(MenuKind kind, Action action = Action::Dossier)
{
    const auto& menu = BackstageMenu();
    for (std::size_t i = 0; i < menu.size(); ++i)
        if (menu[i].kind == kind && (kind != MenuKind::Action || menu[i].action == action)) return static_cast<int>(i);
    return -1;
}

void GoToRow(Game& game, int row)
{
    for (int i = 0; i < 64 && game.GetMenuRow() != row; ++i) game.Handle(GameInput::SelectNext);
}

void SelectRat(Game& game, int rat)
{
    const bool betting = game.GetPhase() == GamePhase::Betting;
    for (int i = 0; i < 64 && game.GetSelected() != rat; ++i)
        game.Handle(betting ? GameInput::SelectNext : GameInput::StakeUp);
}

// Executa um item dos bastidores no rato dado.
bool Use(Game& game, MenuKind kind, int rat, Action action = Action::Dossier)
{
    SelectRat(game, rat);
    GoToRow(game, RowOf(kind, action));
    return game.Handle(GameInput::Confirm);
}

void ToBetting(Game& game)
{
    GoToRow(game, RowOf(MenuKind::ToBetting));
    game.Handle(GameInput::Confirm);
}

// Resolve a busca de seed como o main faria (síncrono).
void Resolve(Game& game)
{
    SeedSearchResult r = FindSeed(game.GetResolveConfig(), game.GetMap(), DurationWindow{0.001f, 3600.0f},
                                  game.GetResolveSeed(), 1, 60.0);
    game.OnRaceResolved(r, game.GetResolveGeneration());
}

void TestMenu()
{
    const auto& menu = BackstageMenu();
    CHECK(menu.size() == static_cast<std::size_t>(ACTION_COUNT) + 4);
    CHECK(menu.back().kind == MenuKind::ToBetting);
    for (int i = 0; i < ACTION_COUNT; ++i) CHECK(RowOf(MenuKind::Action, static_cast<Action>(i)) == i);
}

void TestFlowAndWinningBet()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 100);
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetRace() == nullptr && game.GetPlan() == nullptr);
    CHECK(game.GetSeason().RaceNumber() == 1 && game.GetSeason().TotalRaces() == 3);

    // Em Preparing nada acontece
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(!game.Handle(GameInput::SelectNext));
    game.Update(1.0f);
    CHECK(game.GetPhase() == GamePhase::Preparing);

    // A configuração de planejamento traz os atributos do elenco
    const RaceConfig planCfg = game.GetPlanConfig();
    CHECK(planCfg.Validate(map).empty());
    CHECK(planCfg.traits.size() == 6 && planCfg.speedFactors.size() == 6);

    RacePlan plan = MakePlan(game, 11u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(game.GetPhase() == GamePhase::Backstage);
    CHECK(game.GetRace() != nullptr && game.GetRace()->GetPhase() == RacePhase::Countdown);
    CHECK(game.GetStake() == Game::DEFAULT_STAKE);

    // Pré-temporada: as 10 primeiras vitórias simuladas viram histórico
    int wins = 0;
    for (const RosterRat& r : game.GetSeason().GetRoster()) {
        wins += r.wins;
        CHECK(r.races == 10);
    }
    CHECK(wins == 10 && game.GetSeason().GetRoster()[0].wins == 6);

    // Odds de mercado: com simulação igual para todos, quem tem histórico paga menos
    const auto& odds = game.GetPlan()->odds.odds;
    CHECK(odds[0] < odds[1] && odds[1] < odds[4]);
    CHECK(game.GetMarketProbability().size() == 6);
    CHECK(game.GetPlan()->odds.wins == plan.odds.wins);

    // Nos bastidores o tempo não corre
    game.Update(5.0f);
    CHECK(game.GetRace()->GetPhase() == RacePhase::Countdown);

    ToBetting(game);
    CHECK(game.GetPhase() == GamePhase::Betting);
    // Volta e vai de novo
    CHECK(game.Handle(GameInput::Back));
    CHECK(game.GetPhase() == GamePhase::Backstage);
    ToBetting(game);

    SelectRat(game, plan.predictedWinner);
    game.Handle(GameInput::StakeUp); // 15
    CHECK(game.GetStake() == 15);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Racing); // nada mudou nos bastidores: sem Resolving
    CHECK(game.GetWallet().balance == 85);
    const float odd = odds[static_cast<std::size_t>(plan.predictedWinner)];
    CHECK(game.GetBet().rat == plan.predictedWinner && game.GetBet().stake == 15 && game.GetBet().odd == odd);

    // Durante a corrida: sem trocar aposta nem replanejar
    CHECK(!game.Handle(GameInput::SelectNext));
    CHECK(!game.Handle(GameInput::Replan));
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(!game.Handle(GameInput::Back));
    CHECK(!game.SetMap(map));

    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(game.GetBet().winner == plan.predictedWinner);
    CHECK(game.GetBet().payout == Payout(15, odd));
    CHECK(game.GetWallet().balance == 85 + Payout(15, odd));
    CHECK(game.GetSettlement().winner == plan.predictedWinner && game.GetSettlement().sponsorPrize == 0);
    CHECK(!game.PredictionMismatch());
    CHECK(game.GetRace()->GetElapsed() == plan.predictedDuration);
    CHECK(game.GetSeason().RaceNumber() == 2);
    CHECK(game.GetSeason().GetRoster()[static_cast<std::size_t>(plan.predictedWinner)].races == 11);

    const int gen = game.GetPlanGeneration();
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Preparing && game.GetPlanGeneration() == gen + 1);
    CHECK(game.GetRace() == nullptr);
}

void TestStakeCapAndNavigation()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    CHECK(game.OnPlanReady(MakePlan(game, 12u), game.GetPlanGeneration()));

    // Bastidores: CIMA/BAIXO percorre o menu (dá a volta), ESQ/DIR o rato
    const int rows = static_cast<int>(BackstageMenu().size());
    CHECK(game.GetMenuRow() == 0);
    game.Handle(GameInput::SelectPrev);
    CHECK(game.GetMenuRow() == rows - 1);
    game.Handle(GameInput::SelectNext);
    CHECK(game.GetMenuRow() == 0);
    game.Handle(GameInput::StakeDown);
    CHECK(game.GetSelected() == 5);
    game.Handle(GameInput::StakeUp);
    CHECK(game.GetSelected() == 0);
    CHECK(!game.Handle(GameInput::Back));
    CHECK(!game.Handle(GameInput::Replan));

    ToBetting(game);
    // Teto da 1a corrida: 75
    for (int i = 0; i < 40; ++i) game.Handle(GameInput::StakeUp);
    CHECK(game.GetStake() == 75);
    for (int i = 0; i < 40; ++i) game.Handle(GameInput::StakeDown);
    CHECK(game.GetStake() == 1);
    game.Handle(GameInput::StakeUpFine);
    game.Handle(GameInput::StakeUpFine);
    CHECK(game.GetStake() == 3);
    game.Handle(GameInput::StakeDownFine);
    CHECK(game.GetStake() == 2);
    // Seleção de rato dá a volta
    game.Handle(GameInput::SelectPrev);
    CHECK(game.GetSelected() == 5);
}

void TestBackstagePurchasesAndResolving()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    RacePlan plan = MakePlan(game, 21u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    const std::vector<float> lockedOdds = game.GetPlan()->odds.odds;

    // Dossiê
    int clean = -1;
    for (int i = 0; i < 6 && clean < 0; ++i)
        if (!game.GetBackstage().IsHouseGuarded(i)) clean = i;
    CHECK(clean >= 0);
    CHECK(Use(game, MenuKind::Action, clean, Action::Dossier));
    CHECK(game.GetWallet().balance == 190);
    CHECK(game.GetBackstage().Revealed(clean));
    CHECK(game.GetMessage().find("DOSSIE DE ") == 0 && game.GetMessage().find(" LIBERADO") != std::string::npos);
    // Mesmo item de novo: recusado, sem custo
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(game.GetMessage() == "JA FEITO NESTE RATO" && game.GetWallet().balance == 190);
    CHECK(game.MenuBlockReason(game.GetMenuRow()) == "JA FEITO NESTE RATO");
    CHECK(game.MenuCost(RowOf(MenuKind::Action, Action::Sleeper)) == GetActionInfo(Action::Sleeper).cost);

    // Anabolizante no rato limpo
    const float before = game.GetPlanConfig().speedFactors[static_cast<std::size_t>(clean)];
    CHECK(Use(game, MenuKind::Action, clean, Action::Steroids));
    CHECK(game.GetWallet().balance == 150);
    CHECK(game.GetBackstage().AnyEffect());

    // Ação num rato guardado: multa e nada muda no elenco
    int guarded = -1;
    for (int i = 0; i < 6 && guarded < 0; ++i)
        if (game.GetBackstage().IsHouseGuarded(i)) guarded = i;
    CHECK(guarded >= 0);
    const float guardedSpeed = game.GetSeason().GetRoster()[static_cast<std::size_t>(guarded)].speedMod;
    CHECK(Use(game, MenuKind::Action, guarded, Action::Trip));
    const int trip = GetActionInfo(Action::Trip).cost;
    CHECK(game.GetWallet().balance == 150 - 2 * trip); // custo + multa
    CHECK(game.GetSeason().GetRoster()[static_cast<std::size_t>(guarded)].speedMod == guardedSpeed);
    CHECK(game.GetMessage().find("FLAGRADO") == 0);
    CHECK(game.GetBackstage().KnownGuarded(guarded));

    // Limite de duas ações por corrida
    CHECK(!Use(game, MenuKind::Action, clean, Action::Trap));
    CHECK(game.GetMessage() == "SEM ACOES NESTA CORRIDA");

    // Odds continuam travadas
    CHECK(game.GetPlan()->odds.odds == lockedOdds);

    // Aposta -> Resolving (a corrida mudou)
    ToBetting(game);
    CHECK(game.GetStake() == 10);
    SelectRat(game, clean);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Resolving);
    CHECK(game.GetWallet().balance == 150 - 2 * trip - 10);
    CHECK(std::fabs(game.GetResolveConfig().speedFactors[static_cast<std::size_t>(clean)] - before * STEROIDS_SPEED) < 1e-4f);
    CHECK(game.GetResolveConfig().Validate(map).empty());
    // Nada responde em Resolving; geração antiga é recusada
    CHECK(!game.Handle(GameInput::Confirm));
    game.Update(1.0f);
    CHECK(game.GetPhase() == GamePhase::Resolving);
    SeedSearchResult fake;
    CHECK(!game.OnRaceResolved(fake, game.GetResolveGeneration() - 1));

    Resolve(game);
    CHECK(game.GetPhase() == GamePhase::Racing);
    CHECK(std::fabs(game.GetRace()->GetRats()[static_cast<std::size_t>(clean)].speed -
                    game.GetBaseConfig().speed * before * STEROIDS_SPEED) < 1e-3f);
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(!game.PredictionMismatch());
    CHECK(!game.GetNews().empty() && game.GetNews()[0].find("ANABOLIZANTE EM ") == 0);
}

void TestSponsorTrainLoan()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    RacePlan plan = MakePlan(game, 31u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));

    const int winner = plan.predictedWinner;
    const int cost = game.SponsorCost(winner);
    CHECK(cost >= 40 && cost % 5 == 0);
    SelectRat(game, winner);
    CHECK(game.MenuCost(RowOf(MenuKind::Sponsor)) == cost);
    CHECK(Use(game, MenuKind::Sponsor, winner));
    CHECK(game.GetSeason().GetRoster()[static_cast<std::size_t>(winner)].sponsored);
    CHECK(game.GetWallet().balance == 200 - cost);

    // Treino só em patrocinado
    const int other = (winner + 1) % 6;
    CHECK(!Use(game, MenuKind::Train, other));
    CHECK(game.GetMessage() == "SO PATROCINADOS TREINAM");
    CHECK(Use(game, MenuKind::Train, winner));
    CHECK(game.GetWallet().balance == 170 - cost);

    // Agiota: pega e paga
    CHECK(Use(game, MenuKind::Loan, winner));
    CHECK(game.GetSeason().Debt() == 75 && game.GetWallet().balance == 245 - cost);
    CHECK(game.MenuCost(RowOf(MenuKind::Loan)) == 75);
    CHECK(Use(game, MenuKind::Loan, winner));
    CHECK(game.GetSeason().Debt() == 0 && game.GetWallet().balance == 170 - cost);
    CHECK(Use(game, MenuKind::Loan, winner)); // pega de novo e deixa correr juros

    // O treino mexeu na velocidade: a corrida é refeita
    ToBetting(game);
    SelectRat(game, other);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Resolving);
    Resolve(game);
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(game.GetSettlement().interest == 12 && game.GetSeason().Debt() == 87);
    if (game.GetBet().winner == winner) {
        CHECK(game.GetSettlement().sponsorPrize == 100);
        bool found = false;
        for (const std::string& n : game.GetNews()) found |= n == "PATROCINIO RENDEU 100";
        CHECK(found);
    }
}

void TestFullSeasonAndRestart()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    const float firstSpeed = game.GetSeason().GetRoster()[0].speed;
    for (int race = 1; race <= 3; ++race) {
        CHECK(game.GetSeason().RaceNumber() == race);
        CHECK(game.OnPlanReady(MakePlan(game, 40u + static_cast<std::uint32_t>(race)), game.GetPlanGeneration()));
        if (race == 3) {
            // Última corrida: sonífero proibido e aposta sem teto
            SelectRat(game, 0);
            GoToRow(game, RowOf(MenuKind::Action, Action::Sleeper));
            CHECK(game.MenuBlockReason(game.GetMenuRow()) == "PROIBIDO NA ULTIMA CORRIDA");
        }
        ToBetting(game);
        if (race == 3) {
            for (int i = 0; i < 100; ++i) game.Handle(GameInput::StakeUp);
            CHECK(game.GetStake() == game.GetWallet().balance);
        }
        CHECK(game.Handle(GameInput::Confirm));
        RunRace(game);
        CHECK(game.GetPhase() == GamePhase::Result);
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    CHECK(game.GetSeason().IsOver());
    CHECK(!game.Handle(GameInput::Replan));
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetSeason().RaceNumber() == 1 && game.GetWallet().balance == 200);
    CHECK(!game.GetSeason().PreseasonDone());
    CHECK(game.GetSeason().GetRoster()[0].speed != firstSpeed); // elenco novo
}

void TestStalePlansAndReplan()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 100);
    const int first = game.GetPlanGeneration();
    RacePlan plan = MakePlan(game, 51u);

    CHECK(game.Handle(GameInput::Replan));
    CHECK(game.GetPlanGeneration() == first + 1);
    CHECK(!game.OnPlanReady(plan, first));
    CHECK(game.GetPhase() == GamePhase::Preparing);

    RacePlan cancelled = plan;
    cancelled.cancelled = true;
    CHECK(!game.OnPlanReady(cancelled, game.GetPlanGeneration()));
    RacePlan wrongSize = plan;
    wrongSize.speedFactors.pop_back();
    CHECK(!game.OnPlanReady(wrongSize, game.GetPlanGeneration()));
    RacePlan noProb = plan;
    noProb.odds.probability.clear();
    CHECK(!game.OnPlanReady(noProb, game.GetPlanGeneration()));

    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(!game.OnPlanReady(plan, game.GetPlanGeneration()));

    // Trocar o mapa nos bastidores desfaz os gastos e pede outro plano
    CHECK(Use(game, MenuKind::Action, 0, Action::Dossier));
    CHECK(game.GetWallet().balance == 90);
    const int gen = game.GetPlanGeneration();
    CHECK(game.SetMap(MustLoad("maps/map1.txt")));
    CHECK(game.GetPhase() == GamePhase::Preparing && game.GetPlanGeneration() == gen + 1);
    CHECK(game.GetWallet().balance == 100);
    CHECK(game.GetMap().name == "Map 1 Test 1");
}

void TestAbortUndoesRound()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    CHECK(!game.AbortRace());
    CHECK(game.OnPlanReady(MakePlan(game, 61u), game.GetPlanGeneration()));
    CHECK(!game.AbortRace());

    int clean = -1;
    for (int i = 0; i < 6 && clean < 0; ++i)
        if (!game.GetBackstage().IsHouseGuarded(i)) clean = i;
    const float speedMod = game.GetSeason().GetRoster()[static_cast<std::size_t>(clean)].speedMod;
    CHECK(Use(game, MenuKind::Action, clean, Action::Trip));
    CHECK(game.GetSeason().GetRoster()[static_cast<std::size_t>(clean)].speedMod < speedMod);
    ToBetting(game);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Resolving);

    // Interromper na busca de seed também desfaz tudo
    CHECK(game.AbortRace());
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetWallet().balance == 200);
    CHECK(game.GetSeason().GetRoster()[static_cast<std::size_t>(clean)].speedMod == speedMod);

    // Interromper durante a corrida
    CHECK(game.OnPlanReady(MakePlan(game, 62u), game.GetPlanGeneration()));
    ToBetting(game);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetWallet().balance == 190);
    for (int i = 0; i < 8; ++i) game.Update(0.25f);
    CHECK(game.GetPhase() == GamePhase::Racing && game.GetRace()->GetPhase() == RacePhase::Running);
    CHECK(game.AbortRace());
    CHECK(game.GetWallet().balance == 200 && game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetRace() == nullptr && game.GetPlan() == nullptr);
    CHECK(game.SetMap(MustLoad("maps/map1.txt")));
}

void TestBrokeAndPrediction()
{
    TileMap map = MustLoad("maps/dvd.txt");
    SeasonConfig cfg;
    cfg.startingBalance = 50;
    cfg.races = 5;
    Game game(BaseConfig(), map, cfg, 3u);
    RacePlan plan = MakePlan(game, 71u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    ToBetting(game);
    for (int i = 0; i < 20; ++i) game.Handle(GameInput::StakeUp);
    CHECK(game.GetStake() == 50);
    SelectRat(game, (plan.predictedWinner + 1) % 6);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.Handle(GameInput::SkipCountdown));
    CHECK(!game.Handle(GameInput::SkipCountdown));
    RunRace(game);
    CHECK(game.GetBet().payout == 0 && game.GetWallet().balance == 0);
    CHECK(game.Handle(GameInput::Replan)); // em Result, Replan = próxima corrida

    // Falência: recarrega ao abrir a rodada
    CHECK(game.OnPlanReady(MakePlan(game, 72u), game.GetPlanGeneration()));
    CHECK(game.WasRefilled() && game.GetWallet().balance == 50 && game.GetSeason().WentBroke());

    // Saldo zerado nos bastidores: dá para assistir apostando 0
    CHECK(Use(game, MenuKind::Action, 0, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, 1, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, 2, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, 3, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, 4, Action::Dossier));
    CHECK(game.GetWallet().balance == 0);
    ToBetting(game);
    CHECK(game.GetStake() == 0);
    CHECK(game.Handle(GameInput::Confirm));
    RunRace(game);
    CHECK(game.GetBet().payout == 0);

    // Previsão errada é detectada
    Game other(BaseConfig(), map, 100);
    RacePlan wrong = MakePlan(other, 73u);
    wrong.predictedDuration += 1.0f;
    CHECK(other.OnPlanReady(wrong, other.GetPlanGeneration()));
    ToBetting(other);
    CHECK(other.Handle(GameInput::Confirm));
    RunRace(other);
    CHECK(other.PredictionMismatch());
}

void TestWithRealPlanner()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    PlanOptions opt;
    opt.targetSamples = 50;
    opt.timeBudget = 600.0;
    const DurationWindow window{5.0f, 20.0f};
    game.SetDurationWindow(window);
    RacePlan plan = PlanRace(game.GetPlanConfig(), game.GetMap(), window, 99u, opt);
    CHECK(plan.acceptedWinners.size() == 50);
    CHECK(plan.speedFactors == game.GetPlanConfig().speedFactors);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    ToBetting(game);
    CHECK(game.Handle(GameInput::Confirm));
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(!game.PredictionMismatch());
    CHECK(game.GetRace()->GetElapsed() >= 5.0f && game.GetRace()->GetElapsed() <= 20.0f);
    for (std::size_t i = 0; i < plan.speedFactors.size(); ++i)
        CHECK(std::fabs(game.GetRace()->GetRats()[i].speed - game.GetBaseConfig().speed * plan.speedFactors[i]) < 1e-3f);

    // Segunda corrida com sonífero e ratoeira: busca de seed real na faixa
    CHECK(game.Handle(GameInput::Confirm));
    RacePlan plan2 = PlanRace(game.GetPlanConfig(), game.GetMap(), window, 100u, opt);
    CHECK(game.OnPlanReady(plan2, game.GetPlanGeneration()));
    int clean = -1;
    for (int i = 0; i < 6 && clean < 0; ++i)
        if (!game.GetBackstage().IsHouseGuarded(i)) clean = i;
    CHECK(Use(game, MenuKind::Action, clean, Action::Sleeper));
    CHECK(Use(game, MenuKind::Action, clean, Action::Trap));
    ToBetting(game);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Resolving);
    CHECK(game.GetResolveConfig().traps.size() == 2);
    SeedSearchResult r = FindSeed(game.GetResolveConfig(), game.GetMap(), window, game.GetResolveSeed(), 2000, 60.0);
    CHECK(r.inWindow);
    CHECK(game.OnRaceResolved(r, game.GetResolveGeneration()));
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(!game.PredictionMismatch());
    bool sleeperNews = false, trapNews = false;
    for (const std::string& n : game.GetNews()) {
        sleeperNews |= n.find("SONIFERO") == 0;
        trapNews |= n.find("RATOEIRA") == 0;
    }
    CHECK(sleeperNews && trapNews);
}

void TestMapRotation()
{
    const std::vector<TileMap> pool = {MustLoad("maps/dvd.txt"), MustLoad("maps/pista.txt"), MustLoad("maps/map1.txt"),
                                       MustLoad("maps/labirinto.txt")};
    Game game(BaseConfig(), pool[0], 200);
    CHECK(game.GetSeasonMaps().empty()); // sem pool: mapa fixo
    const int version = game.GetMapVersion();
    game.SetMapPool(pool);
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetSeasonMaps().size() == 3);
    CHECK(game.GetMapVersion() > version);

    std::vector<std::string> names;
    for (int race = 1; race <= 3; ++race) {
        const int idx = game.GetSeasonMaps()[static_cast<std::size_t>(race - 1)];
        CHECK(game.GetMap().name == pool[static_cast<std::size_t>(idx)].name);
        if (race == 1) CHECK(game.GetMap().difficulty == MapDifficulty::Simple);
        if (race == 3) CHECK(game.GetMap().difficulty == MapDifficulty::Hard);
        names.push_back(game.GetMap().name);

        CHECK(game.OnPlanReady(MakePlan(game, 90u + static_cast<std::uint32_t>(race)), game.GetPlanGeneration()));
        CHECK(game.GetPlanConfig().Validate(game.GetMap()).empty());
        if (race == 2) {
            // Interromper não troca o mapa da corrida
            ToBetting(game);
            CHECK(game.Handle(GameInput::Confirm));
            const std::string before = game.GetMap().name;
            CHECK(game.AbortRace());
            CHECK(game.GetMap().name == before && game.GetSeason().RaceNumber() == 2);
            CHECK(game.OnPlanReady(MakePlan(game, 99u), game.GetPlanGeneration()));
        }
        ToBetting(game);
        CHECK(game.Handle(GameInput::Confirm));
        RunRace(game);
        CHECK(game.GetPhase() == GamePhase::Result);
        CHECK(game.GetRace()->GetMap().name == names.back()); // correu no mapa da rodada
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(names[0] != names[1] && names[1] != names[2] && names[0] != names[2]);
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    // O mapa da última corrida fica até a próxima temporada começar
    CHECK(game.GetMap().name == names[2]);

    // Nova temporada: recomeça num mapa simples, com nova ordem sorteada
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetSeason().RaceNumber() == 1);
    CHECK(game.GetMap().difficulty == MapDifficulty::Simple);
    CHECK(game.GetSeasonMaps().size() == 3);

    // Troca manual (modo debug) vale só para a corrida atual
    const int manual = game.GetMapVersion();
    CHECK(game.SetMap(pool[3]));
    CHECK(game.GetMapVersion() == manual + 1 && game.GetMap().name == pool[3].name);
    CHECK(game.OnPlanReady(MakePlan(game, 120u), game.GetPlanGeneration()));
    ToBetting(game);
    CHECK(game.Handle(GameInput::Confirm));
    RunRace(game);
    CHECK(game.Handle(GameInput::Confirm));
    const int next = game.GetSeasonMaps()[1];
    CHECK(game.GetMap().name == pool[static_cast<std::size_t>(next)].name);

    // Pool vazio: volta a não ter ordem; o mapa atual continua
    game.SetMapPool({});
    CHECK(game.GetSeasonMaps().empty());
}

} // namespace

int main()
{
    TestMenu();
    TestFlowAndWinningBet();
    TestStakeCapAndNavigation();
    TestBackstagePurchasesAndResolving();
    TestSponsorTrainLoan();
    TestFullSeasonAndRestart();
    TestStalePlansAndReplan();
    TestAbortUndoesRound();
    TestBrokeAndPrediction();
    TestWithRealPlanner();
    TestMapRotation();
    return TestSummary("GameTest");
}
