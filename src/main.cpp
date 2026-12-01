#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <future>
#include <memory>
#include <random>
#include <string>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "HudText.h"
#include "MapCatalog.h"
#include "MapMesh.h"
#include "Mesh.h"
#include "Primitives.h"
#include "Game.h"
#include "Race.h"
#include "RacePlanner.h"
#include "Season.h"
#include "SeedFinder.h"
#include "Shader.h"
#include "Sprites.h"
#include "Ui.h"
#include "Window.h"

namespace {

const char* VERTEX_SHADER_PATH = "shaders/basic.vert";
const char* FRAGMENT_SHADER_PATH = "shaders/basic.frag";
const char* DEFAULT_MAP_PATH = "maps/dvd.txt";
const char* ASSET_DIR = "assets";

// Os sprites dos ratos têm a hitbox de 24 pixels centrada no quadro (32x32): o
// desenho acompanha o tamanho de cada rato nessa proporção.
constexpr float RAT_HITBOX_PIXELS = 24.0f;
// Desencontra as animações dos ratos (segundos de defasagem por índice).
constexpr double RAT_ANIMATION_PHASE = 0.137;

// Builds Debug já abrem em modo debug; nos demais, use --debug.
#ifdef NDEBUG
constexpr bool DEBUG_BY_DEFAULT = false;
#else
constexpr bool DEBUG_BY_DEFAULT = true;
#endif

const glm::vec3 BORDER_COLOR(0.06f, 0.06f, 0.07f);
const glm::vec3 FLOOR_COLOR(0.30f, 0.52f, 0.24f);
const glm::vec3 SPAWN_COLOR(0.36f, 0.58f, 0.30f);
const glm::vec3 WALL_COLOR(0.13f, 0.22f, 0.11f);
const glm::vec3 GATE_COLOR(0.62f, 0.45f, 0.25f);
// Área de chegada: um verde mais claro e amarelado, para o queijo (amarelo) destacar
const glm::vec3 GOAL_COLOR(0.56f, 0.68f, 0.28f);
const glm::vec3 SPONSOR_COLOR(1.00f, 0.85f, 0.10f);
// Com a luz na direção da normal dos quads (+Z), o shader devolve a cor pura.
const glm::vec3 LIGHT_DIRECTION(0.0f, 0.0f, 1.0f);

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
                "       [--balance N] [--season N] [--frames N] [--debug | --no-debug]\n"
                "  --map ARQUIVO       joga sempre neste mapa; sem ele, cada corrida da temporada usa um\n"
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
                "        ENTER proxima corrida, ESPACO larga ja, M recarrega o mapa, ESC sai\n"
                "        Modo debug: N proximo mapa, SHIFT+N mapa anterior (interrompe a corrida e devolve a aposta)\n",
                program);
}

// Lê os argumentos; retorna false se algum for inválido.
bool ParseArgs(int argc, char** argv, RaceConfig& config, std::string& mapPath, DurationOptions& duration,
               PlanOptions& plan, int& balance, int& seasonRaces, long& maxFrames, bool& seedGiven, bool& debug,
               bool& mapGiven)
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

// Projeção ortográfica que mostra a arena inteira, centralizada, sem distorcer
// (sobra de tela vira borda).
glm::mat4 ArenaProjection(const glm::vec2& arena, float windowAspect)
{
    float arenaAspect = arena.x / arena.y;
    glm::vec2 view = arena;
    if (windowAspect > arenaAspect) view.x = arena.y * windowAspect;
    else view.y = arena.x / windowAspect;
    glm::vec2 pad = (view - arena) * 0.5f;
    return glm::ortho(-pad.x, arena.x + pad.x, -pad.y, arena.y + pad.y, -1.0f, 1.0f);
}

// O quad base é primitives::Plane (XZ, normal +Y); a rotação o deita no plano XY de frente para +Z.
void DrawRect(const Shader& shader, const Mesh& quad, const Rect& rect, const glm::vec3& color)
{
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(rect.center, 0.0f));
    model = glm::scale(model, glm::vec3(rect.halfSize * 2.0f, 1.0f));
    model = glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    shader.SetMat4("model", model);
    shader.SetVec3("color", color);
    quad.Render();
}

// Sprite esticado sobre `rect`, multiplicado por `tint` (branco = cores originais).
void DrawSprite(const Shader& shader, const Mesh& quad, const Rect& rect, const Texture& texture,
                const glm::vec3& tint = glm::vec3(1.0f))
{
    texture.Bind(0);
    shader.SetInt("useTexture", 1);
    DrawRect(shader, quad, rect, tint);
    shader.SetInt("useTexture", 0);
}

// `debugTag` (vazio fora do modo debug) vai no início do título.
std::string BuildTitle(const Game& game, const std::string& debugTag)
{
    const char* mapName = game.GetMap().name.empty() ? "sem nome" : game.GetMap().name.c_str();
    char buffer[192];
    switch (game.GetPhase()) {
    case GamePhase::Preparing:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - calculando odds", mapName);
        break;
    case GamePhase::Backstage:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - bastidores, corrida %d de %d (saldo %d)", mapName,
                      game.GetSeason().RaceNumber(), game.GetSeason().TotalRaces(), game.GetWallet().balance);
        break;
    case GamePhase::Betting:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - apostas abertas (saldo %d)", mapName,
                      game.GetWallet().balance);
        break;
    case GamePhase::Resolving:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - preparando a pista", mapName);
        break;
    case GamePhase::SeasonOver:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - fim da temporada (placar %d)", mapName,
                      game.GetSeason().Score());
        break;
    case GamePhase::Racing:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %d em %s", mapName, game.GetBet().stake,
                      RatColorName(game.GetBet().rat));
        break;
    case GamePhase::Result:
        std::snprintf(buffer, sizeof(buffer), "Rats [%s] - %s venceu (saldo %d)", mapName,
                      RatColorName(game.GetBet().winner), game.GetWallet().balance);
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

// Uma malha (e uma draw call) por tipo de tile. Tipos ausentes ficam vazios.
struct MapMeshes
{
    Mesh spawn, goal, wall, gate;
    std::vector<Rect> goalRegions; // onde o queijo é desenhado

    void Build(const TileMap& map)
    {
        spawn.Create(BuildTileMesh(map, Tile::Spawn));
        goal.Create(BuildTileMesh(map, Tile::Goal));
        wall.Create(BuildTileMesh(map, Tile::Wall));
        gate.Create(BuildTileMesh(map, Tile::Gate));
        goalRegions = map.Regions(Tile::Goal);
    }
};

void DrawMesh(const Shader& shader, const Mesh& mesh, const glm::vec3& color)
{
    shader.SetMat4("model", glm::mat4(1.0f));
    shader.SetVec3("color", color);
    mesh.Render();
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
    if (!ParseArgs(argc, argv, config, mapPath, duration, planOptions, balance, seasonRaces, maxFrames, seedGiven,
                   debug, mapGiven)) {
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
    Window window(1024, 768, "Rats");
    if (!window.Initialize()) return EXIT_FAILURE;
    window.SetCursorLocked(false);

    Shader shader;
    if (!shader.CreateFromFile(VERTEX_SHADER_PATH, FRAGMENT_SHADER_PATH)) return EXIT_FAILURE;

    Mesh quad;
    if (!quad.Create(primitives::Plane(1.0f, 1.0f))) {
        std::fprintf(stderr, "Mesh: geometria vazia\n");
        return EXIT_FAILURE;
    }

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

    // Cena 2D: tudo em z = 0, desenhado em ordem (chão, tiles, ratos, interface)
    glDisable(GL_DEPTH_TEST);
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
                               GLFW_KEY_M,        GLFW_KEY_N,     GLFW_KEY_TAB,  GLFW_KEY_BACKSPACE};
    bool previous[GLFW_KEY_LAST + 1] = {};
    std::string lastTitle;
    float lastTime = static_cast<float>(glfwGetTime());

    for (long frame = 0; !window.ShouldClose() && frame != maxFrames; ++frame) {
        float now = static_cast<float>(glfwGetTime());
        float deltaTime = now - lastTime;
        lastTime = now;

        glfwPollEvents();

        const bool* keys = window.GetKeys();
        auto pressed = [&](int key) { return keys[key] && !previous[key]; };
        const bool shift = keys[GLFW_KEY_LEFT_SHIFT] || keys[GLFW_KEY_RIGHT_SHIFT];

        if (pressed(GLFW_KEY_UP)) game.Handle(GameInput::SelectPrev);
        if (pressed(GLFW_KEY_DOWN)) game.Handle(GameInput::SelectNext);
        if (pressed(GLFW_KEY_LEFT)) game.Handle(shift ? GameInput::StakeDownFine : GameInput::StakeDown);
        if (pressed(GLFW_KEY_RIGHT)) game.Handle(shift ? GameInput::StakeUpFine : GameInput::StakeUp);
        if (pressed(GLFW_KEY_ENTER) || pressed(GLFW_KEY_KP_ENTER)) {
            const GamePhase phaseBefore = game.GetPhase();
            const bool handled = game.Handle(GameInput::Confirm);
            if (phaseBefore == GamePhase::Backstage && !game.GetMessage().empty())
                std::printf("Bastidores: %s (saldo %d)\n", game.GetMessage().c_str(), game.GetWallet().balance);
            if (handled && phaseBefore == GamePhase::Betting) {
                const BetRecord& bet = game.GetBet();
                std::printf("Aposta: %d em %s (odd %.2f), saldo %d\n", bet.stake, RatColorName(bet.rat), bet.odd,
                            game.GetWallet().balance);
            }
            std::fflush(stdout);
        }
        if (pressed(GLFW_KEY_TAB) || pressed(GLFW_KEY_BACKSPACE)) game.Handle(GameInput::Back);
        if (pressed(GLFW_KEY_SPACE)) game.Handle(GameInput::SkipCountdown);
        if (pressed(GLFW_KEY_R)) game.Handle(GameInput::Replan);
        if (pressed(GLFW_KEY_M)) {
            // Recarrega do disco. Fora do modo debug, não interrompe a corrida.
            if (!debug && game.GetPhase() == GamePhase::Racing) {
                std::fprintf(stderr, "Mapa nao recarregado: espere a corrida terminar\n");
            } else {
                switchMap(mapPath, "recarregado");
            }
        }
        if (debug && pressed(GLFW_KEY_N)) {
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
        for (int key : watchedKeys) previous[key] = keys[key];

        // Mapa trocado (nova corrida da temporada, recarga ou modo debug): refaz as
        // malhas e acompanha o arquivo do mapa atual (para a tecla M)
        if (game.GetMapVersion() != meshVersion) {
            const bool fromRotation = game.GetMapVersion() != manualVersion && !game.GetSeasonMaps().empty();
            if (fromRotation) {
                const int race = std::min(game.GetSeason().RaceNumber(), game.GetSeason().TotalRaces()) - 1;
                mapPath = poolPaths[static_cast<std::size_t>(game.GetSeasonMaps()[static_cast<std::size_t>(race)])];
                if (debug) shownIndex = FindMap(catalog, mapPath);
                if (game.GetSeason().RaceNumber() == 1 && game.GetPhase() == GamePhase::Preparing && meshVersion >= 0)
                    printSeasonMaps();
                std::printf("Corrida %d de %d: mapa '%s' (%s)\n", game.GetSeason().RaceNumber(),
                            game.GetSeason().TotalRaces(), game.GetMap().name.c_str(),
                            DifficultyName(game.GetMap().difficulty));
                std::fflush(stdout);
            }
            mapMeshes.Build(game.GetMap());
            meshVersion = game.GetMapVersion();
        }

        // Planejamento em background: um job por geração pedida pelo Game
        if (game.GetPhase() == GamePhase::Preparing) {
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

        const GamePhase before = game.GetPhase();
        game.Update(deltaTime);
        if (before == GamePhase::Racing && game.GetPhase() == GamePhase::Result) {
            const BetRecord& bet = game.GetBet();
            const std::string outcome = bet.payout > 0 ? "voce ganhou " + std::to_string(bet.payout)
                                                       : "voce perdeu " + std::to_string(bet.stake);
            std::printf("%s venceu em %s. %s; saldo %d\n", RatColorName(bet.winner),
                        hud::FormatTimer(game.GetRace()->GetElapsed()).c_str(), outcome.c_str(),
                        game.GetWallet().balance);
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

        const Race* race = game.GetRace();

        // Ao fim da corrida a borda assume a cor do vencedor
        glm::vec3 border = BORDER_COLOR;
        if (game.GetPhase() == GamePhase::Result) border = RatColor(game.GetBet().winner) * 0.45f;
        glClearColor(border.r, border.g, border.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        const glm::vec2 worldSize = game.GetMap().WorldSize();
        shader.Use();
        shader.SetMat4("projection", ArenaProjection(worldSize, window.GetAspectRatio()));
        shader.SetMat4("view", glm::mat4(1.0f));
        shader.SetVec3("lightDirection", LIGHT_DIRECTION);

        DrawRect(shader, quad, Rect{worldSize * 0.5f, worldSize * 0.5f}, FLOOR_COLOR);
        DrawMesh(shader, mapMeshes.spawn, SPAWN_COLOR);
        DrawMesh(shader, mapMeshes.goal, GOAL_COLOR);
        DrawMesh(shader, mapMeshes.wall, WALL_COLOR);
        if (!race || race->IsGateClosed()) DrawMesh(shader, mapMeshes.gate, GATE_COLOR);
        // Queijo no centro de cada área de objetivo, no máximo no tamanho nativo
        if (const Texture* cheese = sprites.cheese.FrameAt(now)) {
            const float side = static_cast<float>(sprites.cheese.GetWidth());
            for (const Rect& region : mapMeshes.goalRegions)
                DrawSprite(shader, quad, CenteredSquare(region, side), *cheese);
        }
        if (race) {
            for (const Trap& trap : race->GetTraps()) {
                const Rect r = race->GetTrapRect(trap);
                DrawRect(shader, quad, r, glm::vec3(0.12f, 0.08f, 0.05f));
                DrawRect(shader, quad, Rect{r.center, r.halfSize * 0.45f}, RatColor(trap.rat) * 0.8f);
            }
            const auto& roster = game.GetSeason().GetRoster();
            const auto& rats = race->GetRats();
            for (std::size_t i = 0; i < rats.size(); ++i) {
                const Rat& rat = rats[i];
                const Rect body = race->GetRatRect(rat);
                const AnimatedSprite& sprite = sprites.rats[i];
                // Atordoado fica apagado e parado no primeiro quadro
                const double animTime = rat.IsStunned() ? 0.0 : now + RAT_ANIMATION_PHASE * static_cast<double>(i);
                if (const Texture* frame = sprite.FrameAt(animTime)) {
                    const Rect drawn = Scaled(body, static_cast<float>(sprite.GetWidth()) / RAT_HITBOX_PIXELS);
                    DrawSprite(shader, quad, drawn, *frame, glm::vec3(rat.IsStunned() ? 0.35f : 1.0f));
                } else {
                    DrawRect(shader, quad, body, rat.IsStunned() ? rat.color * 0.35f : rat.color);
                }
                // Patrocinado ganha um selo dourado no canto superior direito da hitbox
                if (i < roster.size() && roster[i].sponsored)
                    DrawRect(shader, quad, Rect{body.Max() - body.halfSize * 0.15f, body.halfSize * 0.3f},
                             SPONSOR_COLOR);
            }
        }

        // Interface em pixels de tela
        const glm::vec2 screen(static_cast<float>(window.GetBufferWidth()), static_cast<float>(window.GetBufferHeight()));
        if (screen.x > 0.0f && screen.y > 0.0f) {
            shader.SetMat4("projection", glm::ortho(0.0f, screen.x, 0.0f, screen.y, -1.0f, 1.0f));
            float progress = job ? static_cast<float>(job->progress.load()) / static_cast<float>(job->target) : 0.0f;
            if (resolveJob) progress = resolveJob->Progress();
            for (const UiRect& r : BuildScreenUi(game, screen, progress)) DrawRect(shader, quad, r.rect, r.color);
        }

        glUseProgram(0);
        window.SwapBuffers();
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
