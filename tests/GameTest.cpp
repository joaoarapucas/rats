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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.GetSettlement().winner == plan.predictedWinner && game.GetSettlement().players[0].sponsorPrize == 0);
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
    RacePlan plan = MakePlan(game, 31u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));

    const int winner = plan.predictedWinner;
    const int cost = game.SponsorCost(winner);
    CHECK(cost >= 40 && cost % 5 == 0);
    SelectRat(game, winner);
    CHECK(game.MenuCost(RowOf(MenuKind::Sponsor)) == cost);
    CHECK(Use(game, MenuKind::Sponsor, winner));
    CHECK(game.GetSeason().IsSponsoredBy(0, winner) && game.GetSeason().IsSponsored(winner));
    CHECK(game.GetWallet().balance == 200 - cost);

    // Treino só em patrocinado
    const int other = (winner + 1) % 6;
    CHECK(!Use(game, MenuKind::Train, other));
    CHECK(game.GetMessage() == "SO PATROCINADOS TREINAM");
    CHECK(Use(game, MenuKind::Train, winner));
    CHECK(game.GetWallet().balance == 170 - cost);

    // Agiota: pega e paga
    CHECK(Use(game, MenuKind::Loan, winner));
    CHECK(game.GetSeason().Debt(0) == 75 && game.GetWallet().balance == 245 - cost);
    CHECK(game.MenuCost(RowOf(MenuKind::Loan)) == 75);
    CHECK(Use(game, MenuKind::Loan, winner));
    CHECK(game.GetSeason().Debt(0) == 0 && game.GetWallet().balance == 170 - cost);
    CHECK(Use(game, MenuKind::Loan, winner)); // pega de novo e deixa correr juros

    // O treino mexeu na velocidade: a corrida é refeita
    ToBetting(game);
    SelectRat(game, other);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Resolving);
    Resolve(game);
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(game.GetSettlement().players[0].interest == 12 && game.GetSeason().Debt(0) == 87);
    if (game.GetBet().winner == winner) {
        CHECK(game.GetSettlement().players[0].sponsorPrize == 100);
        bool found = false;
        for (const std::string& n : game.GetNews()) found |= n == "PATROCINIO RENDEU 100";
        CHECK(found);
    }
}

void TestFullSeasonAndRestart()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    CHECK(game.StartSeason({"SOLO"}));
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
    // Nova temporada: volta ao cadastro com os mesmos nomes; ENTER começa
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Lobby);
    CHECK(game.GetLobbyNames() == std::vector<std::string>{"SOLO"} && game.GetNameDraft().empty());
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.WasRefilled() && game.GetWallet().balance == 50 && game.GetSeason().GetPlayer(0).wentBroke);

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
    CHECK(other.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.StartSeason({"SOLO"}));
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
    CHECK(game.GetPhase() == GamePhase::Lobby);
    CHECK(game.Handle(GameInput::Confirm)); // mesmos jogadores
    CHECK(game.GetPhase() == GamePhase::Preparing);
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

void TestPlayerNames()
{
    CHECK(PlayerNameChar('a') == 'A' && PlayerNameChar('Z') == 'Z' && PlayerNameChar('7') == '7');
    CHECK(PlayerNameChar('x') == 'X' && PlayerNameChar(' ') == ' ' && PlayerNameChar('-') == '-');
    CHECK(PlayerNameChar(0xE3) == 'A' && PlayerNameChar(0xC1) == 'A'); // ã Á
    CHECK(PlayerNameChar(0xE7) == 'C' && PlayerNameChar(0xC7) == 'C'); // ç Ç
    CHECK(PlayerNameChar(0xE9) == 'E' && PlayerNameChar(0xED) == 'I'); // é í
    CHECK(PlayerNameChar(0xF5) == 'O' && PlayerNameChar(0xFA) == 'U'); // õ ú
    CHECK(PlayerNameChar(0xF1) == 'N' && PlayerNameChar(0xFF) == 'Y'); // ñ ÿ
    CHECK(PlayerNameChar('!') == 0 && PlayerNameChar('_') == 0 && PlayerNameChar(0xF7) == 0 && PlayerNameChar(0xD7) == 0);
    CHECK(PlayerNameChar(0x4E2D) == 0 && PlayerNameChar(0) == 0 && PlayerNameChar(0x1F600) == 0);

    CHECK(CleanPlayerName("  ana   maria  ") == "ANA MARIA");
    CHECK(CleanPlayerName("abcdefghijklmnop") == "ABCDEFGHIJ");
    CHECK(CleanPlayerName("abcdefghi jk") == "ABCDEFGHI"); // espaço no ponto do corte some
    CHECK(CleanPlayerName("Jo\xC3\xA3o") == "JOO");          // UTF-8 cru: só o TypeChar converte acento
    CHECK(CleanPlayerName("?!") == "" && CleanPlayerName("") == "");
}

void TestLobby()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    CHECK(game.GetPhase() == GamePhase::Lobby && game.WantsPlan());

    // O plano chega durante o cadastro: fica guardado até começar
    RacePlan plan = MakePlan(game, 7u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(!game.WantsPlan() && game.GetPhase() == GamePhase::Lobby && game.GetPlan() == nullptr);
    CHECK(!game.OnPlanReady(plan, game.GetPlanGeneration()));

    CHECK(!game.Handle(GameInput::SelectNext) && !game.Handle(GameInput::Replan) && !game.Handle(GameInput::Back));
    CHECK(!game.Handle(GameInput::Erase)); // nada para apagar
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(game.GetMessage() == "DIGITE UM NOME");

    // "Jõao" -> "JOAO"; caractere sem glifo é ignorado; apagar corrige
    for (unsigned int c : {unsigned('J'), 0xF5u, unsigned('a'), unsigned('o')}) CHECK(game.TypeChar(c));
    CHECK(game.GetMessage().empty() && game.GetNameDraft() == "JOAO");
    CHECK(!game.TypeChar('#'));
    CHECK(game.Handle(GameInput::Erase) && game.GetNameDraft() == "JOA");
    CHECK(game.TypeChar('o'));
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetLobbyNames() == std::vector<std::string>{"JOAO"} && game.GetNameDraft().empty());

    // Espaço no começo ou repetido é ignorado; nome repetido é recusado
    CHECK(!game.TypeChar(' '));
    for (char c : std::string("joao")) game.TypeChar(static_cast<unsigned char>(c));
    CHECK(!game.Handle(GameInput::Confirm) && game.GetMessage() == "NOME REPETIDO");
    CHECK(game.GetLobbyNames().size() == 1);
    while (!game.GetNameDraft().empty()) game.Handle(GameInput::Erase);
    for (char c : std::string("ana  b")) game.TypeChar(static_cast<unsigned char>(c));
    CHECK(game.GetNameDraft() == "ANA B");
    while (!game.GetNameDraft().empty()) game.Handle(GameInput::Erase);

    // Nome comprido para no limite
    for (int i = 0; i < 20; ++i) game.TypeChar('m');
    CHECK(static_cast<int>(game.GetNameDraft().size()) == MAX_PLAYER_NAME);
    CHECK(game.Handle(GameInput::Confirm));
    // Apagar com o rascunho vazio tira o último nome
    CHECK(game.Handle(GameInput::Erase));
    CHECK(game.GetLobbyNames() == std::vector<std::string>{"JOAO"});

    // Até MAX_PLAYERS jogadores
    for (int p = 1; p < MAX_PLAYERS; ++p) {
        CHECK(game.TypeChar(static_cast<unsigned int>('A' + p)));
        CHECK(game.Handle(GameInput::Confirm));
    }
    CHECK(static_cast<int>(game.GetLobbyNames().size()) == MAX_PLAYERS);
    CHECK(!game.TypeChar('z') && game.GetMessage().find("MAXIMO") == 0);
    for (int i = 0; i < MAX_PLAYERS - 3; ++i) CHECK(game.Handle(GameInput::Erase));

    // Listas inválidas não começam a temporada
    CHECK(!game.StartSeason({}));
    CHECK(!game.StartSeason({"A", "  "}));
    CHECK(!game.StartSeason(std::vector<std::string>(MAX_PLAYERS + 1, "X")));
    CHECK(game.GetPhase() == GamePhase::Lobby && game.GetLobbyNames().size() == 3);

    // ENTER vazio começa; o plano guardado vale na hora
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.PlayerCount() == 3);
    CHECK(game.GetPlayerName(0) == "JOAO" && game.GetPlayerName(1) == "B" && game.GetPlayerName(2) == "C");
    CHECK(game.GetPhase() == GamePhase::Handoff && game.GetCurrentPlayer() == 0);
    CHECK(game.GetPlan() != nullptr && game.GetPlan()->raceSeed == 7u);
    CHECK(!game.StartSeason({"X"}) && !game.TypeChar('a'));

    // Mapa trocado no cadastro: o plano guardado é descartado e um novo é pedido
    Game other(BaseConfig(), map, 200);
    CHECK(other.OnPlanReady(MakePlan(other, 8u), other.GetPlanGeneration()));
    const int gen = other.GetPlanGeneration();
    CHECK(other.SetMap(MustLoad("maps/map1.txt")));
    CHECK(other.GetPhase() == GamePhase::Lobby && other.WantsPlan() && other.GetPlanGeneration() == gen + 1);
    CHECK(other.StartSeason({"Solo"}));
    CHECK(other.GetPhase() == GamePhase::Preparing && other.GetPlayerName(0) == "SOLO");
}

int FirstUnguarded(const Game& game)
{
    for (int i = 0; i < game.GetBaseConfig().ratCount; ++i)
        if (!game.GetBackstage().IsHouseGuarded(i)) return i;
    return -1;
}

// Passa pela troca de jogador (se houver), vai à aposta e aposta no rato dado.
void PlaceBet(Game& game, int rat)
{
    if (game.GetPhase() == GamePhase::Handoff) game.Handle(GameInput::Confirm);
    ToBetting(game);
    SelectRat(game, rat);
    CHECK(game.Handle(GameInput::Confirm));
}

void TestMultiplayerRound()
{
    TileMap map = MustLoad("maps/dvd.txt");
    Game game(BaseConfig(), map, 200);
    CHECK(game.StartSeason({"ana", "bia", "caio"}));
    CHECK(game.PlayerCount() == 3 && game.GetPlayerName(0) == "ANA" && game.GetPlayerName(2) == "CAIO");
    CHECK(game.GetPhase() == GamePhase::Preparing);
    RacePlan plan = MakePlan(game, 21u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    const std::vector<float> odds = game.GetPlan()->odds.odds;

    // Corrida 1: começa a ANA, depois da tela de passar a vez
    CHECK(game.GetPhase() == GamePhase::Handoff && game.GetCurrentPlayer() == 0 && game.GetTurnIndex() == 0);
    CHECK(!game.Handle(GameInput::SelectNext) && !game.Handle(GameInput::Back));
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Backstage);

    // A casa guarda os mesmos ratos para todos
    const int clean = FirstUnguarded(game);
    CHECK(clean >= 0);
    const int sponsorRat = (clean + 1) % 6;
    const float before = game.GetPlanConfig().speedFactors[static_cast<std::size_t>(clean)];

    // ANA: dossiê e anabolizante no rato limpo; aposta 15 nele
    CHECK(Use(game, MenuKind::Action, clean, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, clean, Action::Steroids));
    CHECK(game.GetWallet().balance == 150);
    ToBetting(game);
    SelectRat(game, clean);
    game.Handle(GameInput::StakeUp);
    CHECK(game.GetStake() == 15);
    CHECK(game.Handle(GameInput::Confirm));

    // Vez da BIA: carteira cheia e bastidores próprios (sem dossiê, ações zeradas)
    CHECK(game.GetPhase() == GamePhase::Handoff && game.GetCurrentPlayer() == 1 && game.GetTurnIndex() == 1);
    CHECK(game.GetBets()[0].placed && game.GetBets()[0].stake == 15 && game.GetBets()[0].rat == clean);
    CHECK(!game.GetBets()[1].placed && !game.GetBets()[2].placed);
    CHECK(game.GetSeason().GetWallet(0).balance == 135);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetWallet().balance == 200);
    CHECK(!game.GetBackstage().Revealed(clean) && game.GetBackstage().ActionsUsed() == 0);
    CHECK(game.GetStake() == Game::DEFAULT_STAKE && game.GetSelected() == 0 && game.GetMenuRow() == 0);
    CHECK(game.GetBackstage().IsHouseGuarded(clean) == false);

    // BIA também dá anabolizante no mesmo rato (os efeitos se somam) e patrocina outro
    CHECK(Use(game, MenuKind::Action, clean, Action::Steroids));
    const int sponsorCost = game.SponsorCost(sponsorRat);
    CHECK(Use(game, MenuKind::Sponsor, sponsorRat));
    CHECK(game.GetSeason().IsSponsoredBy(1, sponsorRat) && !game.GetSeason().IsSponsoredBy(0, sponsorRat));
    PlaceBet(game, sponsorRat);
    const int biaStake = Game::DEFAULT_STAKE;

    // CAIO: patrocina o mesmo rato, pega empréstimo, vai à aposta e volta
    CHECK(game.GetPhase() == GamePhase::Handoff && game.GetCurrentPlayer() == 2);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.SponsorCost(sponsorRat) == sponsorCost);
    CHECK(Use(game, MenuKind::Sponsor, sponsorRat));
    CHECK(Use(game, MenuKind::Loan, 0));
    CHECK(game.GetSeason().Debt(2) == 75 && game.GetSeason().Debt(0) == 0);
    ToBetting(game);
    CHECK(game.Handle(GameInput::Erase)); // apagar também volta aos bastidores
    CHECK(game.GetPhase() == GamePhase::Backstage && game.GetCurrentPlayer() == 2);
    PlaceBet(game, (clean + 2) % 6);

    // Último apostou: a corrida mudou (anabolizante de dois jogadores) -> Resolving
    CHECK(game.GetPhase() == GamePhase::Resolving);
    CHECK(std::fabs(game.GetResolveConfig().speedFactors[static_cast<std::size_t>(clean)] -
                    before * STEROIDS_SPEED * STEROIDS_SPEED) < 1e-4f);
    Resolve(game);
    CHECK(game.GetPhase() == GamePhase::Racing);
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(!game.PredictionMismatch());

    // Cada jogador recebe pela própria aposta e pelo próprio patrocínio
    const int winner = game.GetBets()[0].winner;
    const auto payout = [&](int p) {
        const BetRecord& b = game.GetBets()[static_cast<std::size_t>(p)];
        CHECK(b.winner == winner);
        const int expected = b.rat == winner ? Payout(b.stake, odds[static_cast<std::size_t>(b.rat)]) : 0;
        CHECK(b.payout == expected);
        return expected;
    };
    const int prize = winner == sponsorRat ? 100 : 0;
    CHECK(game.GetSeason().GetWallet(0).balance == 135 + payout(0));
    CHECK(game.GetSeason().GetWallet(1).balance == 200 - 40 - sponsorCost - biaStake + payout(1) + prize);
    CHECK(game.GetSeason().GetWallet(2).balance == 200 - sponsorCost + 75 - Game::DEFAULT_STAKE + payout(2) + prize);
    const RaceSettlement& st = game.GetSettlement();
    CHECK(st.players.size() == 3 && st.winner == winner);
    CHECK(st.players[2].interest == 12 && game.GetSeason().Debt(2) == 87);
    CHECK(st.players[1].sponsorPrize == prize && st.players[2].sponsorPrize == prize && st.players[0].sponsorPrize == 0);

    // Jornal: as duas ações (anônimas) e as linhas por jogador
    int steroidNews = 0;
    bool juros = false, patrocinio = false;
    for (const std::string& n : game.GetNews()) {
        steroidNews += n.find("ANABOLIZANTE EM ") == 0;
        juros |= n == "CAIO JUROS +12";
        patrocinio |= n == "BIA PATROCINIO +100";
    }
    CHECK(steroidNews == 2 && juros && patrocinio == (prize > 0));

    // Corrida 2: a ordem gira (começa a BIA) e cada um lembra o próprio rato e valor
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.OnPlanReady(MakePlan(game, 22u), game.GetPlanGeneration()));
    CHECK(game.GetPhase() == GamePhase::Handoff && game.GetCurrentPlayer() == 1 && game.GetTurnIndex() == 0);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetSelected() == sponsorRat && game.GetStake() == biaStake);
    CHECK(Use(game, MenuKind::Action, 0, Action::Dossier));
    const int biaBalance = game.GetWallet().balance;
    PlaceBet(game, 0);
    CHECK(game.GetCurrentPlayer() == 2);
    const int caioBalance = game.GetSeason().GetWallet(2).balance;

    // Trocar o mapa no meio da rodada desfaz tudo, de todos, e recomeça a rodada
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(Use(game, MenuKind::Action, 1, Action::Dossier));
    CHECK(game.SetMap(MustLoad("maps/dvd.txt")));
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetSeason().GetWallet(1).balance == biaBalance + 10);
    CHECK(game.GetSeason().GetWallet(2).balance == caioBalance);
    CHECK(game.GetBets().empty());
    CHECK(game.OnPlanReady(MakePlan(game, 23u), game.GetPlanGeneration()));
    CHECK(game.GetCurrentPlayer() == 1 && game.GetTurnIndex() == 0);

    // Interromper a corrida também desfaz as apostas de todos
    for (int i = 0; i < 3; ++i) PlaceBet(game, i);
    CHECK(game.GetPhase() == GamePhase::Racing);
    CHECK(game.AbortRace());
    CHECK(game.GetSeason().GetWallet(1).balance == biaBalance + 10);
    CHECK(game.GetSeason().GetWallet(2).balance == caioBalance);

    // Termina a temporada; corrida 3 começa com o CAIO
    CHECK(game.OnPlanReady(MakePlan(game, 24u), game.GetPlanGeneration()));
    for (int i = 0; i < 3; ++i) PlaceBet(game, i);
    RunRace(game);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.OnPlanReady(MakePlan(game, 25u), game.GetPlanGeneration()));
    CHECK(game.GetCurrentPlayer() == 2);
    for (int i = 0; i < 3; ++i) PlaceBet(game, i);
    RunRace(game);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::SeasonOver);
    const std::vector<int> rank = game.GetSeason().Ranking();
    CHECK(rank.size() == 3);
    for (std::size_t i = 1; i < rank.size(); ++i) CHECK(game.GetSeason().Score(rank[i - 1]) >= game.GetSeason().Score(rank[i]));

    // Nova temporada: cadastro com os mesmos nomes, contas zeradas
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Lobby);
    CHECK(game.GetLobbyNames() == (std::vector<std::string>{"ANA", "BIA", "CAIO"}));
    CHECK(game.Handle(GameInput::Erase)); // CAIO sai
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.PlayerCount() == 2 && game.GetSeason().RaceNumber() == 1);
    CHECK(game.GetSeason().GetWallet(0).balance == 200 && game.GetSeason().GetWallet(1).balance == 200);
    CHECK(game.GetSeason().Debt(0) == 0 && !game.GetSeason().IsSponsored(sponsorRat));
}

// Um jogador quebrado assiste apostando 0 enquanto os outros jogam
void TestMultiplayerBrokePlayer()
{
    TileMap map = MustLoad("maps/dvd.txt");
    SeasonConfig cfg;
    cfg.startingBalance = 20;
    cfg.races = 4;
    Game game(BaseConfig(), map, cfg, 5u);
    CHECK(game.StartSeason({"A", "B"}));
    RacePlan plan = MakePlan(game, 31u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    // A gasta tudo em dossiês e aposta 0
    game.Handle(GameInput::Confirm);
    CHECK(Use(game, MenuKind::Action, 0, Action::Dossier));
    CHECK(Use(game, MenuKind::Action, 1, Action::Dossier));
    CHECK(game.GetWallet().balance == 0);
    ToBetting(game);
    CHECK(game.GetStake() == 0);
    CHECK(game.Handle(GameInput::Confirm));
    // B aposta 20 no vencedor previsto (nada mudou na corrida: sem Resolving)
    game.Handle(GameInput::Confirm);
    ToBetting(game);
    for (int i = 0; i < 10; ++i) game.Handle(GameInput::StakeUp);
    CHECK(game.GetStake() == 20);
    SelectRat(game, plan.predictedWinner);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Racing);
    RunRace(game);
    CHECK(game.GetBets()[0].payout == 0 && game.GetBets()[0].stake == 0);
    CHECK(game.GetBets()[1].payout == Payout(20, game.GetPlan()->odds.odds[static_cast<std::size_t>(plan.predictedWinner)]));
    CHECK(game.GetSeason().GetPlayer(0).biggestLoss == 0);

    // Próxima corrida: só A recarrega
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.OnPlanReady(MakePlan(game, 32u), game.GetPlanGeneration()));
    CHECK(game.GetSeason().GetPlayer(0).wentBroke && !game.GetSeason().GetPlayer(1).wentBroke);
    CHECK(game.GetSeason().GetWallet(0).balance == 20);
    CHECK(game.GetCurrentPlayer() == 1 && !game.WasRefilled());
    PlaceBet(game, 0);
    CHECK(game.GetCurrentPlayer() == 0 && game.WasRefilled());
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
    TestPlayerNames();
    TestLobby();
    TestMultiplayerRound();
    TestMultiplayerBrokePlayer();
    return TestSummary("GameTest");
}
