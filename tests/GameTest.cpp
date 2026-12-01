// Testes do fluxo do jogo com aposta.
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

// Plano montado à mão (rápido e com vencedor conhecido): todos com velocidade 1,
// odds 2.00 para o rato 0 e 5.00 para os outros.
RacePlan MakePlan(const RaceConfig& base, const TileMap& map, std::uint32_t seed)
{
    RacePlan plan;
    plan.speedFactors.assign(static_cast<std::size_t>(base.ratCount), 1.0f);
    plan.odds.wins.assign(static_cast<std::size_t>(base.ratCount), 0);
    plan.odds.probability.assign(static_cast<std::size_t>(base.ratCount), 0.1f);
    plan.odds.odds.assign(static_cast<std::size_t>(base.ratCount), 5.0f);
    plan.odds.odds[0] = 2.0f;
    plan.raceSeed = seed;
    RaceConfig cfg = plan.MakeRaceConfig(base);
    SimulationResult sim = SimulateRace(cfg, map, seed, 3600.0f);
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

void TestFlowAndWinningBet()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 100);
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetRace() == nullptr && game.GetPlan() == nullptr);

    // Em Preparing, apostar não faz nada
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(!game.Handle(GameInput::SelectNext));
    game.Update(1.0f);
    CHECK(game.GetPhase() == GamePhase::Preparing);

    RacePlan plan = MakePlan(base, map, 11u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(game.GetPhase() == GamePhase::Betting);
    CHECK(game.GetRace() != nullptr);
    CHECK(game.GetRace()->GetPhase() == RacePhase::Countdown); // ratos no spawn, parados
    CHECK(game.GetStake() == Game::DEFAULT_STAKE);

    // Na fase de aposta o tempo não corre
    game.Update(5.0f);
    CHECK(game.GetRace()->GetPhase() == RacePhase::Countdown);

    // Seleciona o vencedor previsto
    while (game.GetSelected() != plan.predictedWinner) game.Handle(GameInput::SelectNext);
    game.Handle(GameInput::StakeUp); // 15
    CHECK(game.GetStake() == 15);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Racing);
    CHECK(game.GetWallet().balance == 85);
    CHECK(game.GetBet().rat == plan.predictedWinner && game.GetBet().stake == 15);
    const float odd = plan.odds.odds[static_cast<std::size_t>(plan.predictedWinner)];
    CHECK(game.GetBet().odd == odd);

    // Durante a corrida: sem trocar aposta nem replanejar
    CHECK(!game.Handle(GameInput::SelectNext));
    CHECK(!game.Handle(GameInput::Replan));
    CHECK(!game.Handle(GameInput::Confirm));
    CHECK(!game.SetMap(map));

    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(game.GetBet().winner == plan.predictedWinner);
    CHECK(game.GetBet().payout == Payout(15, odd));
    CHECK(game.GetWallet().balance == 85 + Payout(15, odd));
    CHECK(!game.PredictionMismatch());
    CHECK(game.GetRace()->GetElapsed() == plan.predictedDuration);

    // Próxima corrida
    const int gen = game.GetPlanGeneration();
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetPlanGeneration() == gen + 1);
    CHECK(game.GetRace() == nullptr);
}

void TestLosingBetAndStakeLimits()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 30);
    RacePlan plan = MakePlan(base, map, 12u);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));

    // Seleção dá a volta
    game.Handle(GameInput::SelectPrev);
    CHECK(game.GetSelected() == base.ratCount - 1);
    game.Handle(GameInput::SelectNext);
    CHECK(game.GetSelected() == 0);

    // Limites da aposta: [1, saldo]
    for (int i = 0; i < 20; ++i) game.Handle(GameInput::StakeUp);
    CHECK(game.GetStake() == 30);
    for (int i = 0; i < 20; ++i) game.Handle(GameInput::StakeDown);
    CHECK(game.GetStake() == 1);
    game.Handle(GameInput::StakeUpFine);
    game.Handle(GameInput::StakeUpFine);
    CHECK(game.GetStake() == 3);
    game.Handle(GameInput::StakeDownFine);
    CHECK(game.GetStake() == 2);
    for (int i = 0; i < 40; ++i) game.Handle(GameInput::StakeUpFine);
    CHECK(game.GetStake() == 30);

    // Aposta tudo num perdedor
    int loser = (plan.predictedWinner + 1) % base.ratCount;
    while (game.GetSelected() != loser) game.Handle(GameInput::SelectNext);
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetWallet().balance == 0);
    // Espaço pula a contagem
    CHECK(game.Handle(GameInput::SkipCountdown));
    CHECK(game.GetRace()->GetPhase() == RacePhase::Running);
    CHECK(!game.Handle(GameInput::SkipCountdown));
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(game.GetBet().payout == 0);
    CHECK(game.GetWallet().balance == 0);

    // Falência: ao abrir a próxima aposta o saldo volta ao inicial
    CHECK(game.Handle(GameInput::Replan)); // em Result, Replan = próxima corrida
    CHECK(game.OnPlanReady(MakePlan(base, map, 13u), game.GetPlanGeneration()));
    CHECK(game.WasRefilled());
    CHECK(game.GetWallet().balance == 30);
    CHECK(game.GetStake() == 30); // valor lembrado (30) cabe no saldo

    // Aposta menor que o saldo continua lembrada na próxima rodada
    for (int i = 0; i < 4; ++i) game.Handle(GameInput::StakeDown); // 10
    CHECK(game.GetStake() == 10);
    CHECK(game.Handle(GameInput::Replan)); // novos stats sem custo
    CHECK(game.GetWallet().balance == 30);
    CHECK(game.OnPlanReady(MakePlan(base, map, 14u), game.GetPlanGeneration()));
    CHECK(!game.WasRefilled());
    CHECK(game.GetStake() == 10);
}

void TestStalePlansAreIgnored()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 100);
    const int first = game.GetPlanGeneration();
    RacePlan plan = MakePlan(base, map, 21u);

    // Replan em Preparing pede outra geração; o plano antigo é recusado
    CHECK(game.Handle(GameInput::Replan));
    CHECK(game.GetPlanGeneration() == first + 1);
    CHECK(!game.OnPlanReady(plan, first));
    CHECK(game.GetPhase() == GamePhase::Preparing);

    // Plano cancelado ou com tamanho errado é recusado
    RacePlan cancelled = plan;
    cancelled.cancelled = true;
    CHECK(!game.OnPlanReady(cancelled, game.GetPlanGeneration()));
    RacePlan wrongSize = plan;
    wrongSize.speedFactors.pop_back();
    CHECK(!game.OnPlanReady(wrongSize, game.GetPlanGeneration()));

    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    // Depois de aceito, um segundo plano (mesmo da geração atual) é ignorado
    CHECK(!game.OnPlanReady(plan, game.GetPlanGeneration()));

    // Trocar o mapa fora da corrida volta para Preparing com nova geração
    const int gen = game.GetPlanGeneration();
    CHECK(game.SetMap(MustLoad("maps/map1.txt")));
    CHECK(game.GetPhase() == GamePhase::Preparing && game.GetPlanGeneration() == gen + 1);
    CHECK(game.GetMap().name == "Map 1 Test 1");
}

void TestPredictionMismatchIsDetected()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 100);
    RacePlan plan = MakePlan(base, map, 31u);
    plan.predictedDuration += 1.0f; // finge uma previsão errada
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(game.Handle(GameInput::Confirm));
    RunRace(game);
    CHECK(game.PredictionMismatch());
}

void TestAbortRace()
{
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 100);

    // Sem corrida: nada a interromper
    CHECK(!game.AbortRace());
    CHECK(game.OnPlanReady(MakePlan(base, map, 5u), game.GetPlanGeneration()));
    CHECK(!game.AbortRace());
    CHECK(game.GetPhase() == GamePhase::Betting);

    // Durante a corrida: devolve a aposta e pede um novo plano
    CHECK(game.Handle(GameInput::StakeUp));
    const int stake = game.GetStake();
    CHECK(game.Handle(GameInput::Confirm));
    CHECK(game.GetWallet().balance == 100 - stake);
    for (int i = 0; i < 8; ++i) game.Update(0.25f); // 2 s: contagem (1 s) encerrada, ratos correndo
    CHECK(game.GetPhase() == GamePhase::Racing);
    CHECK(game.GetRace()->GetPhase() == RacePhase::Running);
    const int gen = game.GetPlanGeneration();
    CHECK(game.AbortRace());
    CHECK(game.GetWallet().balance == 100);
    CHECK(game.GetPhase() == GamePhase::Preparing);
    CHECK(game.GetPlanGeneration() == gen + 1);
    CHECK(game.GetRace() == nullptr && game.GetPlan() == nullptr);

    // Depois de interromper, a troca de mapa é aceita
    CHECK(game.SetMap(MustLoad("maps/map1.txt")));
    CHECK(game.GetMap().difficulty == MapDifficulty::Hard);
}

void TestWithRealPlanner()
{
    // Integração: plano do planejador real, corrida até o fim
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig base = BaseConfig();
    Game game(base, map, 100);
    PlanOptions opt;
    opt.targetSamples = 50;
    opt.timeBudget = 600.0;
    RacePlan plan = PlanRace(game.GetBaseConfig(), game.GetMap(), DurationWindow{5.0f, 20.0f}, 99u, opt);
    CHECK(game.OnPlanReady(plan, game.GetPlanGeneration()));
    CHECK(game.Handle(GameInput::Confirm));
    RunRace(game);
    CHECK(game.GetPhase() == GamePhase::Result);
    CHECK(!game.PredictionMismatch());
    CHECK(game.GetRace()->GetElapsed() >= 5.0f && game.GetRace()->GetElapsed() <= 20.0f);
    // Os ratos correram com os fatores do plano
    for (std::size_t i = 0; i < plan.speedFactors.size(); ++i)
        CHECK(std::fabs(game.GetRace()->GetRats()[i].speed - base.speed * plan.speedFactors[i]) < 1e-3f);
}

} // namespace

int main()
{
    TestFlowAndWinningBet();
    TestLosingBetAndStakeLimits();
    TestStalePlansAreIgnored();
    TestPredictionMismatchIsDetected();
    TestAbortRace();
    TestWithRealPlanner();
    return TestSummary("GameTest");
}
