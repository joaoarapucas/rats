#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "CameraRig.h"
#include "Confetti.h"
#include "ConfettiRenderer.h"
#include "Font.h"
#include "HudText.h"
#include "Jackpot.h"
#include "MapCatalog.h"
#include "Mesh.h"
#include "PngWriter.h"
#include "PostFx.h"
#include "Primitives.h"
#include "Game.h"
#include "Race.h"
#include "RacePlanner.h"
#include "Season.h"
#include "SeedFinder.h"
#include "Shader.h"
#include "Sprites.h"
#include "ScreenDirector.h"
#include "Ui.h"
#include "UiRenderer.h"
#include "Window.h"
#include "WorldRenderer.h"

namespace {

const char* VERTEX_SHADER_PATH = "shaders/basic.vert";
const char* FRAGMENT_SHADER_PATH = "shaders/basic.frag";
const char* CONFETTI_VERTEX_SHADER_PATH = "shaders/confetti.vert";
const char* CONFETTI_FRAGMENT_SHADER_PATH = "shaders/confetti.frag";
const char* DEFAULT_MAP_PATH = "maps/dvd.txt";
const char* ASSET_DIR = "assets";
const char* FONT_DIR = "assets/fonts";
const char* SHADER_DIR = "shaders";

// Intensidade da vinheta (luz de mesa de jogo) na composição final
constexpr float VIGNETTE = 0.6f;
// Depois que os rolos do jackpot param, a tela segura um instante no "777"
constexpr float JACKPOT_LINGER = 0.6f;

// Builds Debug já abrem em modo debug; nos demais, use --debug.
#ifdef NDEBUG
constexpr bool DEBUG_BY_DEFAULT = false;
#else
constexpr bool DEBUG_BY_DEFAULT = true;
#endif


// Faixa de duração das corridas: --duration tem precedência sobre o cabeçalho do mapa,
// que tem precedência sobre o padrão de DurationWindow.
struct DurationOptions
{
    bool enabled = true;
    bool fromCommandLine = false;
    DurationWindow commandLine;

    DurationWindow Resolve(const TileMap& map) const
    {
        if (!enabled) return DurationWindow{0.001f, 3600.0f}; // sem filtro (até 1 h)
        if (fromCommandLine) return commandLine;
        if (map.hasDuration) return map.duration;
        return DurationWindow{};
    }
};

void PrintUsage(const char* program)
{
    std::printf("Uso: %s [--map ARQUIVO] [--rats N] [--seed S] [--countdown SEG] [--speed V]\n"
                "       [--duration MIN-MAX | --no-duration] [--edge F] [--samples N]\n"
                "       [--balance N] [--season N] [--frames N] [--debug | --no-debug] [--view 2d|3d]\n"
                "       [--size LxA] [--script ARQUIVO]\n"
                "  --view 2d|3d        visao inicial (padrao 3d); V alterna durante o jogo\n"
                "  --size LxA          tamanho inicial da janela (padrao 1024x768)\n"
                "  --script ARQUIVO    roteiro de teclas e capturas (verificacao visual), uma acao por linha:\n"
                "                      wait N | until FASE | key TECLA | type TEXTO | shot ARQUIVO.png |\n"
                "                      resize LxA | quit   (FASE: Lobby, Preparing, Handoff, Backstage,\n"
                "                      Betting, Resolving, Racing, Result, SeasonOver)\n"
                "  --map ARQUIVO      joga sempre neste mapa; sem ele, cada corrida da temporada usa um\n"
                "                      mapa de maps/ (a primeira num simples, a ultima num dificil)\n"
                "  --debug             modo debug: N / SHIFT+N alternam entre os mapas da pasta do mapa\n"
                "                      (ligado por padrao em builds Debug; --no-debug desliga)\n"
                "  --duration MIN-MAX  faixa de duracao das corridas em segundos (padrao: do mapa, ou 90-150)\n"
                "  --no-duration       aceita corridas de qualquer duracao (ate 1 h)\n"
                "  --seed S            semente da temporada (elenco) e do planejamento das corridas\n"
                "  --edge F            margem da casa nas odds (padrao 0.05)\n"
                "  --samples N         corridas simuladas usadas nas odds (padrao 200)\n"
                "  --balance N         saldo inicial da temporada (padrao 200)\n"
                "  --season N          corridas por temporada (padrao 3)\n"
                "Teclas: bastidores: CIMA/BAIXO item, ESQ/DIR rato, ENTER usa\n"
                "        aposta: CIMA/BAIXO rato, ESQ/DIR valor (SHIFT: de 1 em 1), ENTER aposta, TAB volta\n"
                "        ENTER proxima corrida, ESPACO larga ja, M recarrega o mapa, V alterna 2D/3D, ESC sai\n"
                "        Modo debug: N proximo mapa, SHIFT+N mapa anterior (interrompe a corrida e devolve a aposta)\n",
                program);
}

// Lê os argumentos; retorna false se algum for inválido.
// Opções do harness de verificação visual
struct HarnessOptions
{
    std::string scriptPath;
    int width = 1024, height = 768;
};

bool ParseArgs(int argc, char** argv, RaceConfig& config, std::string& mapPath, DurationOptions& duration,
               PlanOptions& plan, int& balance, int& seasonRaces, long& maxFrames, bool& seedGiven, bool& debug,
               bool& mapGiven, bool& view3D, HarnessOptions& harness)
{
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) return false;
        if (std::strcmp(arg, "--no-duration") == 0) {
            duration.enabled = false;
            continue;
        }
        if (std::strcmp(arg, "--debug") == 0 || std::strcmp(arg, "--no-debug") == 0) {
            debug = std::strcmp(arg, "--debug") == 0;
            continue;
        }
        if (i + 1 >= argc) {
            std::fprintf(stderr, "Argumento sem valor: %s\n", arg);
            return false;
        }
        const char* value = argv[++i];
        char* end = nullptr;
        if (std::strcmp(arg, "--map") == 0) {
            mapPath = value;
            mapGiven = true;
            continue;
        }
        if (std::strcmp(arg, "--script") == 0) {
            harness.scriptPath = value;
            continue;
        }
        if (std::strcmp(arg, "--size") == 0) {
            int w = 0, h = 0;
            if (std::sscanf(value, "%dx%d", &w, &h) != 2 || w < 200 || h < 200 || w > 8192 || h > 8192) {
                std::fprintf(stderr, "Valor invalido para --size: %s (ex.: 1280x720)\n", value);
                return false;
            }
            harness.width = w;
            harness.height = h;
            continue;
        }
        if (std::strcmp(arg, "--view") == 0) {
            if (std::strcmp(value, "2d") == 0 || std::strcmp(value, "2D") == 0) {
                view3D = false;
            } else if (std::strcmp(value, "3d") == 0 || std::strcmp(value, "3D") == 0) {
                view3D = true;
            } else {
                std::fprintf(stderr, "Valor invalido para --view: %s (use 2d ou 3d)\n", value);
                return false;
            }
            continue;
        }
        if (std::strcmp(arg, "--duration") == 0) {
            std::string error;
            if (!ParseDurationWindow(value, duration.commandLine, error)) {
                std::fprintf(stderr, "Valor invalido para --duration: %s\n", error.c_str());
                return false;
            }
            duration.fromCommandLine = true;
            continue;
        }
        if (std::strcmp(arg, "--rats") == 0) {
            config.ratCount = static_cast<int>(std::strtol(value, &end, 10));
        } else if (std::strcmp(arg, "--seed") == 0) {
            config.seed = static_cast<std::uint32_t>(std::strtoul(value, &end, 10));
            seedGiven = true;
        } else if (std::strcmp(arg, "--countdown") == 0) {
            config.countdown = std::strtof(value, &end);
        } else if (std::strcmp(arg, "--speed") == 0) {
            config.speed = std::strtof(value, &end);
        } else if (std::strcmp(arg, "--edge") == 0) {
            plan.houseEdge = std::strtof(value, &end);
        } else if (std::strcmp(arg, "--samples") == 0) {
            plan.targetSamples = static_cast<int>(std::strtol(value, &end, 10));
        } else if (std::strcmp(arg, "--balance") == 0) {
            balance = static_cast<int>(std::strtol(value, &end, 10));
        } else if (std::strcmp(arg, "--season") == 0) {
            seasonRaces = static_cast<int>(std::strtol(value, &end, 10));
        } else if (std::strcmp(arg, "--frames") == 0) {
            maxFrames = std::strtol(value, &end, 10);
        } else {
            std::fprintf(stderr, "Argumento desconhecido: %s\n", arg);
            return false;
        }
        if (end == value || *end != '\0') {
            std::fprintf(stderr, "Valor invalido para %s: %s\n", arg, value);
            return false;
        }
    }
    if (!std::isfinite(plan.houseEdge) || plan.houseEdge < 0.0f || plan.houseEdge > 0.5f) {
        std::fprintf(stderr, "--edge deve estar em [0, 0.5]\n");
        return false;
    }
    if (plan.targetSamples < 1 || plan.targetSamples > 100000) {
        std::fprintf(stderr, "--samples deve estar em [1, 100000]\n");
        return false;
    }
    if (balance < 1) {
        std::fprintf(stderr, "--balance deve ser positivo\n");
        return false;
    }
    if (seasonRaces < 1 || seasonRaces > 50) {
        std::fprintf(stderr, "--season deve estar em [1, 50]\n");
        return false;
    }
    return true;
}

// `debugTag` (vazio fora do modo debug) vai no início do título.
std::string BuildTitle(const Game& game, const std::string& debugTag)
{
    const char* mapName = game.GetMap().name.empty() ? "sem nome" : game.GetMap().name.c_str();
    char buffer[192];
    const char* who = game.GetPlayerName(game.GetCurrentPlayer()).c_str();
    switch (game.GetPhase()) {
    case GamePhase::Lobby:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - cadastro de jogadores (%zu)", mapName,
                      game.GetLobbyNames().size());
        break;
    case GamePhase::Preparing:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - calculando odds", mapName);
        break;
    case GamePhase::Handoff:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - vez de %s, corrida %d de %d", mapName, who,
                      game.GetSeason().RaceNumber(), game.GetSeason().TotalRaces());
        break;
    case GamePhase::Backstage:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %s nos bastidores, corrida %d de %d (saldo %d)", mapName,
                      who, game.GetSeason().RaceNumber(), game.GetSeason().TotalRaces(), game.GetWallet().balance);
        break;
    case GamePhase::Betting:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %s apostando (saldo %d)", mapName, who,
                      game.GetWallet().balance);
        break;
    case GamePhase::Resolving:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - preparando a pista", mapName);
        break;
    case GamePhase::SeasonOver: {
        const int leader = game.GetSeason().Ranking().front();
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - fim da temporada (lider %s, placar %d)", mapName,
                      game.GetPlayerName(leader).c_str(), game.GetSeason().Score(leader));
        break;
    }
    case GamePhase::Racing:
        if (game.PlayerCount() > 1)
            std::snprintf(buffer, sizeof(buffer), "Rats [%s] - corrida com %d apostadores", mapName, game.PlayerCount());
        else
            std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %d em %s", mapName, game.GetBet().stake,
                          RatColorName(game.GetBet().rat));
        break;
    case GamePhase::Result:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %s venceu", mapName, RatColorName(game.GetBet().winner));
        break;
    }
    return debugTag.empty() ? std::string(buffer) : debugTag + " " + buffer;
}

// Ex.: "[DEBUG 3/13 dificil]"; "[DEBUG ?/13 simples]" se o mapa atual não está na pasta.
std::string DebugTag(const std::vector<MapEntry>& catalog, int index, MapDifficulty difficulty)
{
    char buffer[64];
    if (index >= 0) {
        std::snprintf(buffer, sizeof(buffer), "[DEBUG %d/%zu %s]", index + 1, catalog.size(),
                      DifficultyName(difficulty));
    } else {
        std::snprintf(buffer, sizeof(buffer), "[DEBUG ?/%zu %s]", catalog.size(), DifficultyName(difficulty));
    }
    return buffer;
}

// Carrega o mapa e confere se a configuração cabe nele. O aviso de mapa sem
// caminho até o objetivo não impede a corrida.
bool LoadMapForRace(const std::string& path, const RaceConfig& config, TileMap& map, std::string& error)
{
    TileMap loaded;
    if (!LoadTileMap(path, loaded, error)) return false;
    std::string configError = config.Validate(loaded);
    if (!configError.empty()) {
        error = path + ": " + configError;
        return false;
    }
    std::string warning = CheckReachable(loaded, config.ratSize);
    if (!warning.empty()) std::fprintf(stderr, "Aviso (%s): %s\n", path.c_str(), warning.c_str());
    map = std::move(loaded);
    return true;
}

// Plano de corrida calculado em background. O destrutor cancela e espera a
// thread, para nunca deixar trabalho solto ao trocar de plano ou sair.
struct PlanJob
{
    int generation = 0;
    std::atomic<bool> cancel{false};
    std::atomic<int> progress{0};
    int target = 1;
    std::chrono::steady_clock::time_point started;
    std::future<RacePlan> future;

    ~PlanJob()
    {
        cancel = true;
        if (future.valid()) future.wait();
    }

    bool Ready() const
    {
        return future.valid() && future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
};

std::unique_ptr<PlanJob> LaunchPlan(const Game& game, const DurationWindow& window, std::uint32_t planSeed,
                                    const PlanOptions& options)
{
    auto job = std::make_unique<PlanJob>();
    job->generation = game.GetPlanGeneration();
    job->target = options.targetSamples;
    job->started = std::chrono::steady_clock::now();
    PlanJob* raw = job.get();
    // Cópias por valor: a thread não depende do Game nem do mapa atuais
    job->future = std::async(std::launch::async, [cfg = game.GetPlanConfig(), map = game.GetMap(), window, planSeed,
                                                  options, raw] {
        return PlanRace(cfg, map, window, planSeed, options, &raw->progress, &raw->cancel);
    });
    return job;
}

// Busca da seed da corrida modificada pelos bastidores, em background. O
// destrutor espera a thread (a busca tem orçamento de tempo próprio).
struct ResolveJob
{
    static constexpr double TIME_BUDGET = 8.0;
    int generation = 0;
    std::chrono::steady_clock::time_point started;
    std::future<SeedSearchResult> future;

    ~ResolveJob()
    {
        if (future.valid()) future.wait();
    }

    bool Ready() const
    {
        return future.valid() && future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    float Progress() const
    {
        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        return static_cast<float>(std::min(1.0, s / 2.0)); // barra cheia em ~2 s (normalmente bem antes)
    }
};

std::unique_ptr<ResolveJob> LaunchResolve(const Game& game, const DurationWindow& window)
{
    auto job = std::make_unique<ResolveJob>();
    job->generation = game.GetResolveGeneration();
    job->started = std::chrono::steady_clock::now();
    job->future = std::async(std::launch::async, [cfg = game.GetResolveConfig(), map = game.GetMap(), window,
                                                  seed = game.GetResolveSeed()] {
        return FindSeed(cfg, map, window, seed, 4000, ResolveJob::TIME_BUDGET);
    });
    return job;
}

void PrintPlan(const RacePlan& plan, const DurationWindow& window, double ms)
{
    std::printf("Odds: %d corrida(s) simulada(s) em %.1f-%.1f s, de %d tentativa(s), em %.0f ms\n", plan.accepted,
                window.min, window.max, plan.attempts, ms);
    for (std::size_t i = 0; i < plan.speedFactors.size(); ++i) {
        std::printf("  %-9s vel %3d  vitorias %4d  odd %6.2f\n", RatColorName(static_cast<int>(i)),
                    static_cast<int>(std::lround(plan.speedFactors[i] * 100.0f)), plan.odds.wins[i],
                    plan.odds.odds[i]);
    }
    if (!plan.inWindow) {
        std::fprintf(stderr, "Aviso: nenhuma corrida simulada caiu na faixa; usando a mais proxima%s\n",
                     plan.predictionValid ? "" : " (sem duracao garantida)");
    }
    std::fflush(stdout);
}

// Roteiro do harness de verificação visual (--script): uma ação por linha.
struct ScriptStep
{
    enum class Kind { Wait, Until, Key, Type, Shot, Resize, Quit } kind = Kind::Wait;
    long count = 0;
    int width = 0, height = 0;
    int key = 0;
    GamePhase phase = GamePhase::Lobby;
    std::string text;
};

bool PhaseFromName(const std::string& name, GamePhase& phase)
{
    static const std::pair<const char*, GamePhase> NAMES[] = {
        {"Lobby", GamePhase::Lobby},         {"Preparing", GamePhase::Preparing}, {"Handoff", GamePhase::Handoff},
        {"Backstage", GamePhase::Backstage}, {"Betting", GamePhase::Betting},     {"Resolving", GamePhase::Resolving},
        {"Racing", GamePhase::Racing},       {"Result", GamePhase::Result},       {"SeasonOver", GamePhase::SeasonOver}};
    for (const auto& [n, p] : NAMES) {
        if (name == n) {
            phase = p;
            return true;
        }
    }
    return false;
}

int KeyFromName(const std::string& name)
{
    static const std::pair<const char*, int> KEYS[] = {
        {"UP", GLFW_KEY_UP},       {"DOWN", GLFW_KEY_DOWN}, {"LEFT", GLFW_KEY_LEFT},   {"RIGHT", GLFW_KEY_RIGHT},
        {"ENTER", GLFW_KEY_ENTER}, {"TAB", GLFW_KEY_TAB},   {"BACKSPACE", GLFW_KEY_BACKSPACE},
        {"SPACE", GLFW_KEY_SPACE}, {"R", GLFW_KEY_R},       {"M", GLFW_KEY_M},         {"N", GLFW_KEY_N},
        {"V", GLFW_KEY_V}};
    for (const auto& [n, k] : KEYS)
        if (name == n) return k;
    return 0;
}

bool LoadScript(const std::string& path, std::vector<ScriptStep>& steps, std::string& error)
{
    std::ifstream file(path);
    if (!file) {
        error = "roteiro nao encontrado: " + path;
        return false;
    }
    std::string line;
    for (int number = 1; std::getline(file, line); ++number) {
        std::istringstream in(line);
        std::string verb;
        if (!(in >> verb) || verb[0] == '#') continue;
        std::string rest;
        std::getline(in >> std::ws, rest);
        ScriptStep step;
        bool ok = true;
        if (verb == "wait") {
            step.kind = ScriptStep::Kind::Wait;
            step.count = std::strtol(rest.c_str(), nullptr, 10);
            ok = step.count > 0;
        } else if (verb == "until") {
            step.kind = ScriptStep::Kind::Until;
            ok = PhaseFromName(rest, step.phase);
        } else if (verb == "key") {
            step.kind = ScriptStep::Kind::Key;
            step.key = KeyFromName(rest);
            ok = step.key != 0;
        } else if (verb == "type") {
            step.kind = ScriptStep::Kind::Type;
            step.text = rest;
        } else if (verb == "shot") {
            step.kind = ScriptStep::Kind::Shot;
            step.text = rest;
            ok = !rest.empty();
        } else if (verb == "resize") {
            step.kind = ScriptStep::Kind::Resize;
            ok = std::sscanf(rest.c_str(), "%dx%d", &step.width, &step.height) == 2 && step.width >= 200 &&
                 step.height >= 200;
        } else if (verb == "quit") {
            step.kind = ScriptStep::Kind::Quit;
        } else {
            ok = false;
        }
        if (!ok) {
            error = path + ":" + std::to_string(number) + ": linha invalida: " + line;
            return false;
        }
        steps.push_back(step);
    }
    return true;
}

// Executa o roteiro quadro a quadro. Teclas e textos saem um por quadro (o
// jogo processa cada um antes do próximo); capturas acontecem depois do
// desenho do quadro em que aparecem.
class ScriptRunner
{
public:
    static constexpr long UNTIL_TIMEOUT = 60L * 60L; // quadros

    explicit ScriptRunner(std::vector<ScriptStep> steps) : steps(std::move(steps)) {}

    struct Frame
    {
        std::vector<int> keys;
        std::string typed;
        std::vector<std::string> shots;
        int width = 0, height = 0; // > 0: redimensionar a janela
        bool quit = false;
    };

    // `phase`: fase exibida; `settled`: tela estável (sem transição nem retenção)
    Frame Advance(GamePhase phase, bool settled)
    {
        Frame f;
        while (index < steps.size()) {
            const ScriptStep& step = steps[index];
            switch (step.kind) {
            case ScriptStep::Kind::Wait:
                if (waited < step.count) {
                    ++waited;
                    return f;
                }
                waited = 0;
                ++index;
                continue;
            case ScriptStep::Kind::Until:
                if (phase == step.phase && settled) {
                    waited = 0;
                    ++index;
                    continue;
                }
                if (++waited > UNTIL_TIMEOUT) {
                    std::fprintf(stderr, "Roteiro: tempo esgotado esperando a fase (passo %zu)\n", index + 1);
                    f.quit = true;
                }
                return f;
            case ScriptStep::Kind::Key:
                f.keys.push_back(step.key);
                ++index;
                return f;
            case ScriptStep::Kind::Type:
                f.typed = step.text;
                ++index;
                return f;
            case ScriptStep::Kind::Shot:
                // A captura fecha o quadro: o próximo passo só roda depois dela
                f.shots.push_back(step.text);
                ++index;
                return f;
            case ScriptStep::Kind::Resize:
                f.width = step.width;
                f.height = step.height;
                ++index;
                return f;
            case ScriptStep::Kind::Quit:
                f.quit = true;
                return f;
            }
        }
        f.quit = true; // fim do roteiro
        return f;
    }

private:
    std::vector<ScriptStep> steps;
    std::size_t index = 0;
    long waited = 0;
};

} // namespace

int main(int argc, char** argv)
{
    RaceConfig config;
    std::string mapPath = DEFAULT_MAP_PATH;
    long maxFrames = -1; // --frames N: encerra após N frames (testes automatizados)
    bool seedGiven = false;
    DurationOptions duration;
    PlanOptions planOptions;
    int balance = 200;
    int seasonRaces = 3;
    bool debug = DEBUG_BY_DEFAULT;
    bool mapGiven = false;
    bool view3D = true;
    HarnessOptions harness;
    if (!ParseArgs(argc, argv, config, mapPath, duration, planOptions, balance, seasonRaces, maxFrames, seedGiven,
                   debug, mapGiven, view3D, harness)) {
        PrintUsage(argv[0]);
        return EXIT_FAILURE;
    }

    std::random_device randomDevice;
    std::uint32_t nextPlanSeed = seedGiven ? config.seed : randomDevice();

    // Pior caso de velocidade na temporada: rato mais rápido do elenco, treinado
    // em todas as corridas e com anabolizante (o menor tamanho é checado na corrida)
    RaceConfig worstCase = config;
    worstCase.speedFactors.assign(static_cast<std::size_t>(config.ratCount), 1.7f);

    TileMap map;
    std::string mapError;
    if (!LoadMapForRace(mapPath, worstCase, map, mapError)) {
        std::fprintf(stderr, "Mapa invalido: %s\n", mapError.c_str());
        return EXIT_FAILURE;
    }

    // A janela é declarada primeiro para ser destruída por último:
    // todos os objetos OpenGL abaixo precisam do contexto vivo no destrutor.
    std::unique_ptr<ScriptRunner> script;
    if (!harness.scriptPath.empty()) {
        std::vector<ScriptStep> steps;
        std::string error;
        if (!LoadScript(harness.scriptPath, steps, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return EXIT_FAILURE;
        }
        script = std::make_unique<ScriptRunner>(std::move(steps));
    }

    // Fontes: métricas e atlas na CPU (antes do contexto, sem depender dele)
    FontSet fonts;
    {
        std::string error;
        if (!fonts.Load(FONT_DIR, error) || !fonts.BakeAtlas(error)) {
            std::fprintf(stderr, "Fontes: %s\n", error.c_str());
            return EXIT_FAILURE;
        }
    }

    Window window(harness.width, harness.height, "Rats");
    if (!window.Initialize()) return EXIT_FAILURE;
    window.SetCursorLocked(false);

    Shader shader;
    if (!shader.CreateFromFile(VERTEX_SHADER_PATH, FRAGMENT_SHADER_PATH)) return EXIT_FAILURE;

    Mesh quad, cube;
    if (!quad.Create(primitives::Plane(1.0f, 1.0f)) || !cube.Create(primitives::Cube(1.0f))) {
        std::fprintf(stderr, "Mesh: geometria vazia\n");
        return EXIT_FAILURE;
    }
    const RenderKit kit{shader, quad, cube};

    // Confete da vitória: simulação na CPU, desenho instanciado
    ConfettiRenderer confettiRenderer;
    if (!confettiRenderer.Initialize(CONFETTI_VERTEX_SHADER_PATH, CONFETTI_FRAGMENT_SHADER_PATH)) return EXIT_FAILURE;
    ConfettiSystem confetti;

    // Interface (formas SDF + texto) e pós-processamento (bloom, vinheta, transições)
    UiRenderer uiRenderer;
    if (!uiRenderer.Initialize(SHADER_DIR, fonts)) {
        std::fprintf(stderr, "Interface: falha ao iniciar o renderer\n");
        return EXIT_FAILURE;
    }
    PostFx post;
    if (!post.Initialize(SHADER_DIR)) return EXIT_FAILURE;

    MapMeshes mapMeshes;

    // Sprites: o que faltar é desenhado como quadrado colorido
    GameSprites sprites;
    {
        std::vector<std::string> spriteErrors;
        sprites.Load(ASSET_DIR, spriteErrors);
        for (const std::string& e : spriteErrors) std::fprintf(stderr, "Aviso (sprite): %s\n", e.c_str());
    }
    shader.Use();
    shader.SetInt("sprite", 0);
    shader.SetInt("useTexture", 0);
    shader.SetFloat("fade", 0.0f);
    shader.SetVec4("topColor", glm::vec4(0.0f));

    // Cada passe liga ou desliga o depth test: o 3D usa, o 2D e a interface
    // desenham em ordem (chão, tiles, ratos, interface)
    glEnable(GL_CULL_FACE);

    SeasonConfig seasonConfig;
    seasonConfig.races = seasonRaces;
    seasonConfig.startingBalance = balance;
    seasonConfig.houseEdge = planOptions.houseEdge;
    Game game(config, map, seasonConfig, nextPlanSeed);
    game.SetDurationWindow(duration.Resolve(map));
    std::unique_ptr<PlanJob> job;
    std::unique_ptr<ResolveJob> resolveJob;

    // Rodízio de mapas: sem --map, cada corrida usa um mapa válido da pasta (o
    // modelo template.txt fica de fora); o Game sorteia a ordem da temporada.
    std::vector<std::string> poolPaths;
    if (!mapGiven) {
        std::vector<TileMap> pool;
        std::vector<std::string> errors;
        for (const MapEntry& entry : ListMaps(MapDirectory(mapPath), &errors)) {
            if (IsTemplateMap(entry.path)) continue;
            TileMap loaded;
            if (!LoadMapForRace(entry.path, worstCase, loaded, mapError)) {
                std::fprintf(stderr, "Mapa fora do rodizio: %s\n", mapError.c_str());
                continue;
            }
            pool.push_back(std::move(loaded));
            poolPaths.push_back(entry.path);
        }
        for (const std::string& e : errors) std::fprintf(stderr, "Aviso: %s\n", e.c_str());
        if (pool.empty()) std::fprintf(stderr, "Aviso: nenhum mapa para o rodizio; usando %s\n", mapPath.c_str());
        else game.SetMapPool(pool);
    }
    auto printSeasonMaps = [&] {
        if (game.GetSeasonMaps().empty()) {
            std::printf("Mapa fixo '%s' (%s), %d ratos\n", game.GetMap().name.c_str(),
                        DifficultyName(game.GetMap().difficulty), config.ratCount);
        } else {
            std::printf("Temporada de %d corridas:", game.GetSeason().TotalRaces());
            for (int idx : game.GetSeasonMaps())
                std::printf(" %s;", poolPaths[static_cast<std::size_t>(idx)].c_str());
            std::printf("\n");
        }
        std::fflush(stdout);
    };
    printSeasonMaps();

    // Modo debug: catálogo da pasta do mapa inicial, relido a cada troca (mapas
    // novos ou editados aparecem sem reiniciar). `cursorPath` é a posição no
    // catálogo; difere de mapPath só quando o último mapa escolhido era inválido,
    // para a próxima tecla seguir adiante em vez de travar nele.
    const std::string mapDirectory = MapDirectory(mapPath);
    std::vector<MapEntry> catalog;
    std::string cursorPath = mapPath;
    int shownIndex = -1; // posição de mapPath no catálogo (para o título), -1 se não estiver nele
    auto refreshCatalog = [&] {
        std::vector<std::string> errors;
        catalog = ListMaps(mapDirectory, &errors);
        for (const std::string& e : errors) std::fprintf(stderr, "Aviso (debug): %s\n", e.c_str());
        shownIndex = FindMap(catalog, mapPath);
    };
    if (debug) {
        refreshCatalog();
        std::printf("Modo debug: %zu mapa(s) em %s; N proximo, SHIFT+N anterior\n", catalog.size(),
                    mapDirectory.c_str());
        for (std::size_t i = 0; i < catalog.size(); ++i) {
            std::printf("  %2zu. %-8s %-24s %s\n", i + 1, DifficultyName(catalog[i].difficulty),
                        catalog[i].name.c_str(), catalog[i].path.c_str());
        }
        std::fflush(stdout);
    }

    int meshVersion = -1;   // versão do mapa das malhas atuais
    int manualVersion = -1; // versão do último mapa trocado à mão (M / N)

    // Troca o mapa exibido; em caso de erro mantém o atual.
    auto switchMap = [&](const std::string& path, const char* verb) {
        TileMap loaded;
        if (!LoadMapForRace(path, worstCase, loaded, mapError)) {
            std::fprintf(stderr, "Mapa nao %s: %s\n", verb, mapError.c_str());
            return false;
        }
        if (game.AbortRace()) std::printf("Corrida interrompida; aposta devolvida\n");
        map = std::move(loaded);
        game.SetMap(map);
        manualVersion = game.GetMapVersion();
        game.SetDurationWindow(duration.Resolve(map));
        mapPath = path;
        if (debug) shownIndex = FindMap(catalog, mapPath);
        std::printf("Mapa %s:'%s' (%dx%d, %s)\n", verb, map.name.c_str(), map.width, map.height,
                    DifficultyName(map.difficulty));
        std::fflush(stdout);
        return true;
    };

    // Teclas com ação na borda de subida
    const int watchedKeys[] = {GLFW_KEY_UP,       GLFW_KEY_DOWN,  GLFW_KEY_LEFT, GLFW_KEY_RIGHT,
                               GLFW_KEY_ENTER,    GLFW_KEY_KP_ENTER, GLFW_KEY_SPACE, GLFW_KEY_R,
                               GLFW_KEY_M,        GLFW_KEY_N,     GLFW_KEY_TAB,  GLFW_KEY_BACKSPACE,
                               GLFW_KEY_V};
    bool previous[GLFW_KEY_LAST + 1] = {};
    std::string lastTitle;
    float lastTime = static_cast<float>(glfwGetTime());
    float winSeconds = -1.0f; // instante (glfwGetTime) da última vitória, para o zoom

    // Telas: a mesa (apostas) e a arena (corrida), com transições entre elas
    ScreenDirector director(game.GetPhase());
    JackpotReels reels;
    bool reelsSettled = false;

    for (long frame = 0; !window.ShouldClose() && frame != maxFrames; ++frame) {
        float now = static_cast<float>(glfwGetTime());
        float deltaTime = now - lastTime;
        lastTime = now;

        glfwPollEvents();

        ScriptRunner::Frame scripted;
        if (script) {
            scripted = script->Advance(director.Displayed(), !director.InputBlocked());
            if (scripted.quit && scripted.shots.empty()) break;
            if (scripted.width > 0) window.SetSize(scripted.width, scripted.height);
        }
        auto scriptedKey = [&](int key) {
            return std::find(scripted.keys.begin(), scripted.keys.end(), key) != scripted.keys.end();
        };

        // Enquanto a tela não acompanha o jogo (transição, jackpot terminando),
        // as teclas do jogo ficam suspensas
        const bool inputOpen = !director.InputBlocked();
        const bool* keys = window.GetKeys();
        auto pressed = [&](int key) { return inputOpen && (scriptedKey(key) || (keys[key] && !previous[key])); };
        const bool shift = keys[GLFW_KEY_LEFT_SHIFT] || keys[GLFW_KEY_RIGHT_SHIFT];

        // Cadastro: letras viram o nome; os atalhos de letra (M, N, V) ficam desligados
        const bool typing = game.GetPhase() == GamePhase::Lobby;
        for (unsigned int codepoint : window.TakeTypedChars())
            if (typing && inputOpen) game.TypeChar(codepoint);
        for (char ch : scripted.typed)
            if (typing && inputOpen) game.TypeChar(static_cast<unsigned char>(ch));

        if (pressed(GLFW_KEY_UP)) game.Handle(GameInput::SelectPrev);
        if (pressed(GLFW_KEY_DOWN)) game.Handle(GameInput::SelectNext);
        if (pressed(GLFW_KEY_LEFT)) game.Handle(shift ? GameInput::StakeDownFine : GameInput::StakeDown);
        if (pressed(GLFW_KEY_RIGHT)) game.Handle(shift ? GameInput::StakeUpFine : GameInput::StakeUp);
        if (pressed(GLFW_KEY_ENTER) || pressed(GLFW_KEY_KP_ENTER)) {
            const GamePhase phaseBefore = game.GetPhase();
            const bool handled = game.Handle(GameInput::Confirm);
            if (phaseBefore == GamePhase::Backstage && !game.GetMessage().empty())
                std::printf("Bastidores: %s (saldo %d)\n", game.GetMessage().c_str(), game.GetWallet().balance);
            if (handled && phaseBefore == GamePhase::Lobby && game.GetPhase() != GamePhase::Lobby) {
                std::printf("Temporada com %d jogador(es):", game.PlayerCount());
                for (int p = 0; p < game.PlayerCount(); ++p) std::printf(" %s;", game.GetPlayerName(p).c_str());
                std::printf("\n");
            }
            if (handled && phaseBefore == GamePhase::Betting) {
                const int player = (game.GetPhase() == GamePhase::Handoff || game.GetPhase() == GamePhase::Backstage)
                                       ? (game.GetCurrentPlayer() + game.PlayerCount() - 1) % game.PlayerCount()
                                       : game.GetCurrentPlayer();
                const BetRecord& bet = game.GetBets()[static_cast<std::size_t>(player)];
                std::printf("Aposta de %s: %d em %s (odd %.2f), saldo %d\n", game.GetPlayerName(player).c_str(),
                            bet.stake, RatColorName(bet.rat), bet.odd, game.GetSeason().GetWallet(player).balance);
            }
            std::fflush(stdout);
        }
        if (pressed(GLFW_KEY_TAB)) game.Handle(GameInput::Back);
        if (pressed(GLFW_KEY_BACKSPACE)) game.Handle(GameInput::Erase);
        if (pressed(GLFW_KEY_SPACE)) game.Handle(GameInput::SkipCountdown);
        if (pressed(GLFW_KEY_R)) game.Handle(GameInput::Replan);
        if (!typing && pressed(GLFW_KEY_M)) {
            // Recarrega do disco. Fora do modo debug, não interrompe a corrida.
            if (!debug && game.GetPhase() == GamePhase::Racing) {
                std::fprintf(stderr, "Mapa nao recarregado: espere a corrida terminar\n");
            } else {
                switchMap(mapPath, "recarregado");
            }
        }
        if (debug && !typing && pressed(GLFW_KEY_N)) {
            refreshCatalog();
            const int target = CycleMap(static_cast<int>(catalog.size()), FindMap(catalog, cursorPath),
                                        shift ? -1 : 1);
            if (target < 0) {
                std::fprintf(stderr, "Nenhum mapa valido em %s\n", mapDirectory.c_str());
            } else {
                cursorPath = catalog[static_cast<std::size_t>(target)].path;
                switchMap(cursorPath, "trocado");
            }
        }
        // Alternar 2D/3D vale mesmo durante transições
        if (!typing && (scriptedKey(GLFW_KEY_V) || (keys[GLFW_KEY_V] && !previous[GLFW_KEY_V]))) {
            view3D = !view3D;
            std::printf("Visao %s\n", view3D ? "3D" : "2D");
            std::fflush(stdout);
        }
        for (int key : watchedKeys) previous[key] = keys[key];

        // Mapa trocado (nova corrida da temporada, recarga ou modo debug): refaz as
        // malhas e acompanha o arquivo do mapa atual (para a tecla M)
        if (game.GetMapVersion() != meshVersion) {
            const bool fromRotation = game.GetMapVersion() != manualVersion && !game.GetSeasonMaps().empty();
            if (fromRotation) {
                const int race = std::min(game.GetSeason().RaceNumber(), game.GetSeason().TotalRaces()) - 1;
                mapPath = poolPaths[static_cast<std::size_t>(game.GetSeasonMaps()[static_cast<std::size_t>(race)])];
                if (debug) shownIndex = FindMap(catalog, mapPath);
                const bool opening = game.GetPhase() == GamePhase::Preparing || game.GetPhase() == GamePhase::Lobby;
                if (game.GetSeason().RaceNumber() == 1 && opening && meshVersion >= 0)
                    printSeasonMaps();
                std::printf("Corrida %d de %d: mapa '%s' (%s)\n", game.GetSeason().RaceNumber(),
                            game.GetSeason().TotalRaces(), game.GetMap().name.c_str(),
                            DifficultyName(game.GetMap().difficulty));
                std::fflush(stdout);
            }
            mapMeshes.Build(game.GetMap());
            meshVersion = game.GetMapVersion();
        }

        // Planejamento em background: um job por geração pedida pelo Game (já
        // começa durante o cadastro dos jogadores)
        if (game.WantsPlan()) {
            if (job && job->generation != game.GetPlanGeneration()) job.reset(); // cancela o antigo
            if (!job) {
                game.SetDurationWindow(duration.Resolve(game.GetMap()));
                job = LaunchPlan(game, duration.Resolve(game.GetMap()), nextPlanSeed++, planOptions);
            }
            if (job->Ready()) {
                RacePlan plan = job->future.get();
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                      job->started).count();
                if (game.OnPlanReady(plan, job->generation)) PrintPlan(plan, duration.Resolve(game.GetMap()), ms);
                job.reset();
            }
        } else if (job) {
            job.reset();
        }

        // Corrida modificada pelos bastidores: uma busca por geração pedida pelo Game
        if (game.GetPhase() == GamePhase::Resolving) {
            if (resolveJob && resolveJob->generation != game.GetResolveGeneration()) resolveJob.reset();
            if (!resolveJob) resolveJob = LaunchResolve(game, duration.Resolve(game.GetMap()));
            if (resolveJob->Ready()) {
                SeedSearchResult found = resolveJob->future.get();
                if (game.OnRaceResolved(found, resolveJob->generation) && !found.inWindow)
                    std::fprintf(stderr, "Aviso: corrida modificada fora da faixa de duracao (%.1f s)\n", found.duration);
                resolveJob.reset();
            }
        } else if (resolveJob) {
            resolveJob.reset();
        }

        // A corrida só começa quando a arena aparece (não corre por trás das fichas)
        const GamePhase before = game.GetPhase();
        if (!(director.InputBlocked() && game.GetPhase() == GamePhase::Racing)) game.Update(deltaTime);
        const glm::vec2 screen(static_cast<float>(window.GetBufferWidth()), static_cast<float>(window.GetBufferHeight()));
        if (before == GamePhase::Racing && game.GetPhase() == GamePhase::Result) {
            confetti.Burst(screen, RatColor(game.GetBet().winner), static_cast<std::uint32_t>(frame));
            winSeconds = now;
            std::printf("%s venceu em %s\n", RatColorName(game.GetBet().winner),
                        hud::FormatTimer(game.GetRace()->GetElapsed()).c_str());
            for (int p = 0; p < game.PlayerCount(); ++p) {
                const BetRecord& bet = game.GetBets()[static_cast<std::size_t>(p)];
                const std::string outcome = bet.payout > 0 ? "ganhou " + std::to_string(bet.payout)
                                                           : "perdeu " + std::to_string(bet.stake);
                std::printf("  %s %s; saldo %d\n", game.GetPlayerName(p).c_str(), outcome.c_str(),
                            game.GetSeason().GetWallet(p).balance);
            }
            for (const std::string& line : game.GetNews()) std::printf("  jornal: %s\n", line.c_str());
            if (game.PredictionMismatch())
                std::fprintf(stderr, "Aviso: corrida divergiu da pre-simulada; determinismo quebrado\n");
            std::fflush(stdout);
        }

        std::string title =
            BuildTitle(game, debug ? DebugTag(catalog, shownIndex, game.GetMap().difficulty) : std::string());
        if (title != lastTitle) {
            window.SetTitle(title.c_str());
            lastTitle = title;
        }

        // Fase exibida, jackpot e transições
        const GamePhase shownBefore = director.Displayed();
        if (IsLoadingPhase(shownBefore)) {
            // Trabalho real das odds / da pista; se o jogo já avançou, os rolos vão ao 7
            float work = 1.0f;
            if (game.GetPhase() == shownBefore) {
                work = 0.0f;
                if (job) work = static_cast<float>(job->progress.load()) / static_cast<float>(job->target);
                if (resolveJob) work = resolveJob->Progress();
            }
            reels.Update(deltaTime, work);
            reelsSettled = reels.Done() && reels.SecondsSinceDone() >= JACKPOT_LINGER;
        }
        director.Update(deltaTime, game.GetPhase(), reelsSettled);
        if (director.DisplayChanged()) {
            if (IsLoadingPhase(director.Displayed())) {
                reels.Reset();
                reelsSettled = false;
            }
            if (ScreenOf(shownBefore) == Screen::Arena && director.DisplayedScreen() != Screen::Arena) confetti.Clear();
        }
        if (director.TransitionStarted()) post.CaptureSnapshot();

        confetti.Update(deltaTime, screen);

        const bool hasScreen = screen.x > 0.0f && screen.y > 0.0f;
        if (hasScreen) post.Resize(window.GetBufferWidth(), window.GetBufferHeight());
        if (hasScreen && post.Ready()) {
            const bool arena = director.DisplayedScreen() == Screen::Arena;
            const glm::vec2 worldSize = game.GetMap().WorldSize();
            const WorldFrame world{game, mapMeshes, sprites, static_cast<double>(now)};
            const float aspect = window.GetAspectRatio();

            // Zoom de vitória: no resultado, a câmera se aproxima do vencedor e o põe no
            // centro da área que o painel deixa livre
            const Race* finished = game.GetRace();
            const int winner = finished ? finished->GetWinner() : -1;
            const Rect focus = VictoryFocusRect(game, screen);
            const bool victory = arena && game.GetPhase() == GamePhase::Result && winSeconds >= 0.0f && winner >= 0 &&
                                 winner < static_cast<int>(finished->GetRats().size()) && focus.halfSize.x > 0.0f;
            const float zoom = victory ? VictoryZoomProgress(now - winSeconds) : 0.0f;

            post.BeginScene(BORDER_COLOR);
            // Fundo: feltro na mesa; carpete na arena, tingido do vencedor no resultado
            if (arena) post.DrawBackground(1, now, victory ? RatColor(winner) : glm::vec3(0.0f), 0.45f * zoom);
            else post.DrawBackground(0, now, glm::vec3(0.0f), 0.0f);

            if (arena) {
                glm::vec2 winnerPosition(0.0f), focusNdc(0.0f);
                float viewHeight = 0.0f;
                if (victory) {
                    winnerPosition = finished->GetRats()[static_cast<std::size_t>(winner)].position;
                    focusNdc = focus.center / screen * 2.0f - 1.0f;
                    viewHeight = VictoryViewHeight(worldSize, finished->GetConfig().ratSize);
                }
                if (view3D) {
                    CameraPose pose = OverviewCamera(game.GetMap(), mapMeshes.wallHeight, aspect, now);
                    if (zoom > 0.0f)
                        pose = MixPoses(pose,
                                        VictoryCamera(winnerPosition, viewHeight, aspect, focusNdc, now - winSeconds),
                                        zoom);
                    const float distance = glm::length(pose.eye - pose.target);
                    DrawArena3D(kit, world, pose, SceneProjection(SCENE_FOV_Y, aspect, distance, worldSize));
                } else {
                    glm::vec4 bounds = ArenaBounds(worldSize, aspect);
                    if (zoom > 0.0f)
                        bounds = glm::mix(bounds, FocusBounds(winnerPosition, viewHeight, aspect, focusNdc), zoom);
                    DrawArena2D(kit, world, OrthoFromBounds(bounds));
                }
            }

            // Interface; na mesa, o mapa 2D é desenhado na vaga que a interface reserva
            UiContext uiContext;
            uiContext.screen = screen;
            uiContext.fonts = &fonts;
            uiContext.phase = director.Displayed();
            uiContext.time = now;
            uiContext.reels = &reels;
            const UiFrame ui = BuildScreenUi(game, uiContext);
            const std::size_t mapLayer = ui.mapSlot ? ui.mapLayer : ui.items.size();
            uiRenderer.Draw(ui, 0, mapLayer, screen, kit, sprites, now);
            if (ui.mapSlot) {
                const Rect slot = *ui.mapSlot;
                const glm::ivec2 lo(glm::floor(slot.Min())), size(glm::round(slot.halfSize * 2.0f));
                glViewport(lo.x, lo.y, size.x, size.y);
                glEnable(GL_SCISSOR_TEST);
                glScissor(lo.x, lo.y, size.x, size.y);
                DrawArena2D(kit, world, OrthoFromBounds(ArenaBounds(worldSize, slot.halfSize.x / slot.halfSize.y)));
                glDisable(GL_SCISSOR_TEST);
                glViewport(0, 0, post.Width(), post.Height());
            }
            uiRenderer.Draw(ui, mapLayer, ui.items.size(), screen, kit, sprites, now);

            // Confete por cima de tudo (uma draw call instanciada)
            confettiRenderer.Draw(confetti.Pieces(), screen);

            post.EndScene(now, VIGNETTE);
            post.Present(director.Style(), director.Progress());

            for (const std::string& path : scripted.shots) {
                std::vector<std::uint8_t> pixels;
                if (post.ReadPresented(pixels) && png::Write(path, post.Width(), post.Height(), 4, pixels))
                    std::printf("Captura: %s\n", path.c_str());
                else
                    std::fprintf(stderr, "Captura falhou: %s\n", path.c_str());
                std::fflush(stdout);
            }
        }

        glUseProgram(0);
        window.SwapBuffers();
        if (scripted.quit) break;
    }
    job.reset(); // cancela um plano em andamento antes de destruir o resto
    resolveJob.reset();

    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        std::fprintf(stderr, "OpenGL: erro 0x%04X\n", err);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
