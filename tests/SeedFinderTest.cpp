// Testes da escolha de seed por pré-simulação (não precisam de contexto OpenGL).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "SeedFinder.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++checks;                                                                   \
        if (!(cond)) {                                                              \
            ++failures;                                                             \
            std::fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                           \
    } while (0)

TileMap MustLoad(const char* path)
{
    TileMap map;
    std::string error;
    if (!LoadTileMap(path, map, error)) std::fprintf(stderr, "load falhou: %s\n", error.c_str());
    return map;
}

void TestParseDurationWindow()
{
    DurationWindow w;
    std::string error;
    CHECK(ParseDurationWindow("90-150", w, error) && w.min == 90.0f && w.max == 150.0f);
    CHECK(ParseDurationWindow(" 5.5 - 20 ", w, error) && w.min == 5.5f && w.max == 20.0f);
    CHECK(ParseDurationWindow("30-30", w, error) && w.min == 30.0f && w.max == 30.0f);

    const char* bad[] = {"150-90", "0-10", "-5-10", "abc", "10", "10-", "-10", "nan-5", "5-inf", "5-10-20", ""};
    for (const char* text : bad) {
        DurationWindow untouched;
        untouched.min = 1.0f;
        untouched.max = 2.0f;
        bool ok = ParseDurationWindow(text, untouched, error);
        if (ok) std::fprintf(stderr, "aceitou indevidamente: '%s'\n", text);
        CHECK(!ok);
        CHECK(!error.empty());
        CHECK(untouched.min == 1.0f && untouched.max == 2.0f); // saída intacta no erro
    }

    DurationWindow d{10.0f, 20.0f};
    CHECK(d.Contains(10.0f) && d.Contains(20.0f) && d.Contains(15.0f));
    CHECK(!d.Contains(9.99f) && !d.Contains(20.01f));
    CHECK(d.Distance(15.0f) == 0.0f && d.Distance(5.0f) == 5.0f && d.Distance(26.0f) == 6.0f);
}

void TestSimulateIsDeterministic()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    for (std::uint32_t seed : {3u, 42u}) {
        SimulationResult a = SimulateRace(c, map, seed, 3600.0f);
        SimulationResult b = SimulateRace(c, map, seed, 3600.0f);
        CHECK(a.finished && b.finished);
        CHECK(a.duration == b.duration);
        CHECK(a.winner == b.winner && a.winner >= 0);
    }

    // Limite curto: aborta sem terminar, logo depois do limite
    SimulationResult cut = SimulateRace(c, map, 3u, 1.0f);
    CHECK(!cut.finished);
    CHECK(cut.winner == -1);
    CHECK(cut.duration > 1.0f && cut.duration < 1.0f + 2.0f * c.fixedTimeStep);
}

// A corrida exibida (Update com frames de tamanho variável, contagem regressiva,
// limite de frame) precisa repetir exatamente a pré-simulada.
void TestRealTimeReplayMatchesPrediction()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    c.countdown = 3.0f;
    std::mt19937 frameRng(99);
    std::uniform_real_distribution<float> frameDt(0.001f, 0.05f);

    for (std::uint32_t seed : {3u, 42u, 1000u}) {
        SimulationResult predicted = SimulateRace(c, map, seed, 3600.0f);
        CHECK(predicted.finished);

        RaceConfig live = c;
        live.seed = seed;
        Race race(live, map);
        int frames = 0;
        while (race.GetPhase() != RacePhase::Finished && frames < 10000000) {
            // De vez em quando um "travamento" maior que o limite de frame
            float dt = (frames % 997 == 0) ? 0.4f : frameDt(frameRng);
            race.Update(dt);
            ++frames;
        }
        CHECK(race.GetPhase() == RacePhase::Finished);
        CHECK(race.GetWinner() == predicted.winner);
        CHECK(race.GetElapsed() == predicted.duration); // mesmos passos, mesma soma em float
    }
}

void TestFindSeedInWindow()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    const DurationWindow window{90.0f, 150.0f};
    for (std::uint32_t first : {1u, 500u, 123456u, 4294967290u}) { // o último dá a volta em 2^32
        SeedSearchResult r = FindSeed(c, map, window, first, 5000, 30.0);
        CHECK(r.inWindow);
        CHECK(r.finished);
        CHECK(window.Contains(r.duration));
        CHECK(r.attempts >= 1);
        CHECK(r.seed == static_cast<std::uint32_t>(first + static_cast<std::uint32_t>(r.attempts - 1)));

        // A seed devolvida reproduz o que foi previsto
        SimulationResult again = SimulateRace(c, map, r.seed, 3600.0f);
        CHECK(again.duration == r.duration && again.winner == r.winner);
        std::printf("  map1 90-150 a partir de %u: seed %u, %.1f s, %d tentativa(s)\n", first, r.seed, r.duration,
                    r.attempts);
    }
}

void TestFindSeedUnreachableWindow()
{
    // No dvd as corridas duram segundos: 600-700 s é inalcançável
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig c;
    const DurationWindow window{600.0f, 700.0f};
    SeedSearchResult r = FindSeed(c, map, window, 1u, 40, 60.0);
    CHECK(!r.inWindow);
    CHECK(r.finished);
    CHECK(r.attempts == 40);

    // Devolve a mais longa (mais próxima da faixa) entre as 40 testadas
    float longest = 0.0f;
    for (std::uint32_t s = 1; s <= 40; ++s) longest = std::fmax(longest, SimulateRace(c, map, s, 700.0f).duration);
    CHECK(r.duration == longest);

    // Faixa abaixo das corridas mais curtas, mas com algumas terminando logo acima
    // do mínimo: devolve a mais curta entre as que terminaram até o máximo
    SeedSearchResult low = FindSeed(c, map, DurationWindow{0.5f, 6.0f}, 1u, 40, 60.0);
    float shortest = 1e9f;
    for (std::uint32_t s = 1; s <= 40; ++s) {
        SimulationResult sim = SimulateRace(c, map, s, 6.0f);
        if (sim.finished) shortest = std::fmin(shortest, sim.duration);
    }
    CHECK(low.inWindow || low.duration == shortest);
    if (shortest >= 0.5f && shortest <= 6.0f) CHECK(low.inWindow && low.duration <= 6.0f);

    // Nenhuma candidata termina antes do máximo: devolve a primeira, marcada como não terminada
    TileMap map1 = MustLoad("maps/map1.txt");
    SeedSearchResult none = FindSeed(c, map1, DurationWindow{0.5f, 1.0f}, 7u, 5, 60.0);
    CHECK(!none.inWindow && !none.finished);
    CHECK(none.seed == 7u && none.attempts == 5);

    // maxAttempts inválido vira 1
    SeedSearchResult one = FindSeed(c, map, window, 1u, 0, 60.0);
    CHECK(one.attempts == 1);
}

void TestFindSeedRespectsTimeBudget()
{
    TileMap map = MustLoad("maps/map1.txt");
    RaceConfig c;
    // Faixa impossível e orçamento curto: para pelo relógio, bem antes das tentativas
    const auto start = std::chrono::steady_clock::now();
    SeedSearchResult r = FindSeed(c, map, DurationWindow{0.5f, 1.0f}, 1u, 1000000, 0.2);
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(!r.inWindow);
    CHECK(r.attempts < 1000000);
    CHECK(elapsed < 1.0); // orçamento + uma candidata
}

void TestAcceptedRacesAreFair()
{
    // Filtrar por duração não pode favorecer uma cor: em corridas aceitas, nenhuma
    // cor fica abaixo da metade ou acima do dobro da média de vitórias.
    TileMap map = MustLoad("maps/dvd.txt");
    RaceConfig c;
    const DurationWindow window{5.0f, 20.0f};
    const int RACES = 300;
    std::vector<int> wins(static_cast<std::size_t>(c.ratCount), 0);
    int outside = 0;
    std::uint32_t next = 1;
    double totalAttempts = 0.0;
    for (int i = 0; i < RACES; ++i) {
        SeedSearchResult r = FindSeed(c, map, window, next, 5000, 30.0);
        next = r.seed + 1;
        outside += !r.inWindow;
        totalAttempts += r.attempts;
        if (r.winner >= 0) ++wins[static_cast<std::size_t>(r.winner)];
    }
    CHECK(outside == 0);
    const double mean = static_cast<double>(RACES) / c.ratCount;
    std::printf("  dvd 5-20: %d corridas aceitas, %.2f tentativas em media; vitorias:", RACES, totalAttempts / RACES);
    for (int w : wins) {
        std::printf(" %d", w);
        CHECK(w > mean * 0.5 && w < mean * 2.0);
    }
    std::printf("\n");
}

} // namespace

int main()
{
    TestParseDurationWindow();
    TestSimulateIsDeterministic();
    TestRealTimeReplayMatchesPrediction();
    TestFindSeedInWindow();
    TestFindSeedUnreachableWindow();
    TestFindSeedRespectsTimeBudget();
    TestAcceptedRacesAreFair();

    std::printf("SeedFinderTest: %d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
