#include "WorldRenderer.h"

#include <algorithm>
#include <cmath>

#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>

#include "Game.h"
#include "MapMesh.h"
#include "Race.h"
#include "Season.h"
#include "Shader.h"
#include "Sprites.h"
#include "Texture.h"
#include "Theme.h"

namespace {

// Os sprites dos ratos têm a hitbox de 24 pixels centrada no quadro (32x32): o
// desenho acompanha o tamanho de cada rato nessa proporção.
constexpr float RAT_HITBOX_PIXELS = 24.0f;
// Desencontra as animações dos ratos (segundos de defasagem por índice).
constexpr double RAT_ANIMATION_PHASE = 0.137;

const glm::vec3 FLOOR_COLOR = theme::WORLD_FLOOR;
const glm::vec3 SPAWN_COLOR = theme::WORLD_SPAWN;
const glm::vec3 WALL_COLOR = theme::WORLD_WALL;
// No 3D as laterais são laca escura e o topo um friso dourado que acende no bloom
const glm::vec3 WALL_COLOR_3D = theme::WORLD_WALL_SIDE;
const glm::vec3 GATE_COLOR = theme::WORLD_GATE;
// Área de chegada em vermelho roleta, para o queijo (amarelo) destacar
const glm::vec3 GOAL_COLOR = theme::WORLD_GOAL;
const glm::vec3 SPONSOR_COLOR = theme::GOLD;
const glm::vec3 TRAP_COLOR = theme::WORLD_TRAP;

// 2D: com a luz na direção da normal dos quads (+Z), o shader devolve a cor pura.
const glm::vec3 LIGHT_2D(0.0f, 0.0f, 1.0f);
// 3D: luz vinda de cima, um pouco do sudoeste, para cada face lateral ter um tom.
const glm::vec3 LIGHT_3D = glm::normalize(glm::vec3(-0.30f, -0.45f, 0.84f));

// Alturas no 3D, em tiles
constexpr float WALL_HEIGHT_TILES = 1.25f;
constexpr float GATE_HEIGHT_TILES = 0.5f;
// Elevações para evitar z-fighting entre superfícies coplanares (em tiles)
constexpr float TILE_LIFT = 0.04f;
constexpr float TRAP_LIFT = 0.08f;
constexpr float TRAP_MARK_LIFT = 0.12f;

// Billboards: fração da elevação da câmera com que o sprite se inclina para trás.
// De pé (0) o sprite fica achatado visto de cima; 0.6 mantém ~90% da altura e
// ainda deixa o sprite "em pé" no cenário.
constexpr float BILLBOARD_LEAN = 0.6f;

// Câmera 3D: arena inteira vista de cima, inclinada, com um balanço lento de yaw
// (dá movimento à cena e mostra os billboards girando; 0 deixa a câmera parada)
constexpr float OVERVIEW_PITCH = 55.0f;
constexpr float OVERVIEW_SWAY_DEG = 8.0f;
constexpr float OVERVIEW_SWAY_SPEED = 0.25f; // rad/s

// Zoom de vitória: altura de vista em tamanhos de rato (ou essa fração do menor
// lado da arena, o que for maior), inclinação, giro lento e duração da aproximação
constexpr float VICTORY_VIEW_RATS = 12.0f;
constexpr float VICTORY_ARENA_FRACTION = 0.45f;
constexpr float VICTORY_PITCH = 50.0f;
constexpr float VICTORY_ORBIT_SPEED = 10.0f; // graus/s
constexpr float VICTORY_ZOOM_SECONDS = 1.2f;

// Billboard com a base em `base` deslocada `sink` para baixo ao longo do próprio
// eixo vertical do sprite (a margem transparente abaixo do pé fica sob o chão).
glm::mat4 SpriteBillboard(const glm::vec3& base, const glm::vec2& size, const glm::vec3& eye, float sink)
{
    glm::mat4 model = BillboardModel(base, size, eye, BILLBOARD_LEAN);
    const glm::vec3 up = -glm::vec3(model[2]) / size.y;
    model[3] -= glm::vec4(up * sink, 0.0f);
    return model;
}

void DrawModel(const Shader& shader, const Mesh& mesh, const glm::mat4& model, const glm::vec3& color)
{
    shader.SetMat4("model", model);
    shader.SetVec3("color", color);
    mesh.Render();
}

// O quad base é primitives::Plane (XZ, normal +Y); a rotação o deita no plano XY de frente para +Z.
glm::mat4 FlatRectModel(const Rect& rect, float z)
{
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(rect.center, z));
    model = glm::scale(model, glm::vec3(rect.halfSize * 2.0f, 1.0f));
    return glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
}

// Quad texturizado (sem iluminação), multiplicado por `tint` (branco = cores originais).
void DrawTextured(const Shader& shader, const Mesh& quad, const glm::mat4& model, const Texture& texture,
                  const glm::vec3& tint)
{
    texture.Bind(0);
    shader.SetInt("useTexture", 1);
    DrawModel(shader, quad, model, tint);
    shader.SetInt("useTexture", 0);
}

double RatAnimationTime(const Rat& rat, std::size_t index, double now)
{
    // Atordoado fica parado no primeiro quadro
    return rat.IsStunned() ? 0.0 : now + RAT_ANIMATION_PHASE * static_cast<double>(index);
}

glm::vec3 RatTint(const Rat& rat)
{
    return glm::vec3(rat.IsStunned() ? 0.35f : 1.0f);
}

} // namespace

void MapMeshes::Build(const TileMap& map)
{
    spawn.Create(BuildTileMesh(map, Tile::Spawn));
    goal.Create(BuildTileMesh(map, Tile::Goal));
    wall.Create(BuildTileMesh(map, Tile::Wall));
    gate.Create(BuildTileMesh(map, Tile::Gate));
    wallHeight = WALL_HEIGHT_TILES * map.tileSize;
    gateHeight = GATE_HEIGHT_TILES * map.tileSize;
    wallBlocks.Create(BuildTileBlocks(map, Tile::Wall, wallHeight));
    gateBlocks.Create(BuildTileBlocks(map, Tile::Gate, gateHeight));
    goalRegions = map.Regions(Tile::Goal);
}

glm::mat4 OrthoFromBounds(const glm::vec4& bounds)
{
    return glm::ortho(bounds.x, bounds.y, bounds.z, bounds.w, -1.0f, 1.0f);
}

glm::mat4 ArenaProjection(const glm::vec2& arena, float windowAspect)
{
    return OrthoFromBounds(ArenaBounds(arena, windowAspect));
}

void DrawRect(const Shader& shader, const Mesh& quad, const Rect& rect, const glm::vec3& color)
{
    DrawModel(shader, quad, FlatRectModel(rect, 0.0f), color);
}

void DrawSpriteRect(const RenderKit& kit, const glm::mat4& projection, const Rect& rect, const Texture& texture,
                    const glm::vec3& tint, float alpha)
{
    const Shader& shader = kit.shader;
    shader.Use();
    shader.SetMat4("projection", projection);
    shader.SetMat4("view", glm::mat4(1.0f));
    shader.SetVec3("lightDirection", LIGHT_2D);
    shader.SetFloat("fade", 1.0f - glm::clamp(alpha, 0.0f, 1.0f));
    DrawTextured(shader, kit.quad, FlatRectModel(rect, 0.0f), texture, tint);
    shader.SetFloat("fade", 0.0f);
}

void DrawArena2D(const RenderKit& kit, const WorldFrame& frame, const glm::mat4& projection)
{
    const Shader& shader = kit.shader;
    const Mesh& quad = kit.quad;
    const Game& game = frame.game;
    const MapMeshes& meshes = frame.meshes;
    const GameSprites& sprites = frame.sprites;
    const glm::vec2 worldSize = game.GetMap().WorldSize();
    const Race* race = game.GetRace();

    glDisable(GL_DEPTH_TEST);
    shader.Use();
    shader.SetMat4("projection", projection);
    shader.SetMat4("view", glm::mat4(1.0f));
    shader.SetVec3("lightDirection", LIGHT_2D);

    DrawRect(shader, quad, Rect{worldSize * 0.5f, worldSize * 0.5f}, FLOOR_COLOR);
    DrawModel(shader, meshes.spawn, glm::mat4(1.0f), SPAWN_COLOR);
    DrawModel(shader, meshes.goal, glm::mat4(1.0f), GOAL_COLOR);
    DrawModel(shader, meshes.wall, glm::mat4(1.0f), WALL_COLOR);
    if (!race || race->IsGateClosed()) DrawModel(shader, meshes.gate, glm::mat4(1.0f), GATE_COLOR);
    // Queijo no centro de cada área de objetivo, no máximo no tamanho nativo
    if (const Texture* cheese = sprites.cheese.FrameAt(frame.now)) {
        const float side = static_cast<float>(sprites.cheese.GetWidth());
        for (const Rect& region : meshes.goalRegions)
            DrawTextured(shader, quad, FlatRectModel(CenteredSquare(region, side), 0.0f), *cheese, glm::vec3(1.0f));
    }
    if (!race) return;

    for (const Trap& trap : race->GetTraps()) {
        const Rect r = race->GetTrapRect(trap);
        DrawRect(shader, quad, r, TRAP_COLOR);
        DrawRect(shader, quad, Rect{r.center, r.halfSize * 0.45f}, RatColor(trap.rat) * 0.8f);
    }
    const auto& rats = race->GetRats();
    for (std::size_t i = 0; i < rats.size(); ++i) {
        const Rat& rat = rats[i];
        const Rect body = race->GetRatRect(rat);
        const AnimatedSprite& sprite = sprites.rats[i];
        if (const Texture* tex = sprite.FrameAt(RatAnimationTime(rat, i, frame.now))) {
            const Rect drawn = Scaled(body, static_cast<float>(sprite.GetWidth()) / RAT_HITBOX_PIXELS);
            DrawTextured(shader, quad, FlatRectModel(drawn, 0.0f), *tex, RatTint(rat));
        } else {
            DrawRect(shader, quad, body, rat.IsStunned() ? rat.color * 0.35f : rat.color);
        }
        // Patrocinado ganha um selo dourado no canto superior direito da hitbox
        if (game.GetSeason().IsSponsored(static_cast<int>(i)))
            DrawRect(shader, quad, Rect{body.Max() - body.halfSize * 0.15f, body.halfSize * 0.3f}, SPONSOR_COLOR);
    }
}

void DrawArena3D(const RenderKit& kit, const WorldFrame& frame, const CameraPose& pose, const glm::mat4& projection)
{
    const Shader& shader = kit.shader;
    const Mesh& quad = kit.quad;
    const Game& game = frame.game;
    const MapMeshes& meshes = frame.meshes;
    const GameSprites& sprites = frame.sprites;
    const TileMap& map = game.GetMap();
    const glm::vec2 worldSize = map.WorldSize();
    const float t = map.tileSize;
    const Race* race = game.GetRace();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glClear(GL_DEPTH_BUFFER_BIT);
    shader.Use();
    shader.SetMat4("projection", projection);
    shader.SetMat4("view", ViewMatrix(pose));
    shader.SetVec3("lightDirection", LIGHT_3D);

    // Chão e tiles planos, cada camada um pouco acima da anterior
    const glm::mat4 lifted = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, TILE_LIFT * t));
    DrawModel(shader, quad, FlatRectModel(Rect{worldSize * 0.5f, worldSize * 0.5f}, 0.0f), FLOOR_COLOR);
    DrawModel(shader, meshes.spawn, lifted, SPAWN_COLOR);
    DrawModel(shader, meshes.goal, lifted, GOAL_COLOR);

    // Blocos extrudados: paredes de laca com friso dourado no topo
    shader.SetVec4("topColor", glm::vec4(theme::WORLD_WALL_TOP, theme::WORLD_WALL_TOP_GLOW));
    DrawModel(shader, meshes.wallBlocks, glm::mat4(1.0f), WALL_COLOR_3D);
    shader.SetVec4("topColor", glm::vec4(0.0f));
    if (!race || race->IsGateClosed()) DrawModel(shader, meshes.gateBlocks, glm::mat4(1.0f), GATE_COLOR);

    // Queijo: billboard de pé no centro de cada área de objetivo
    if (const Texture* cheese = sprites.cheese.FrameAt(frame.now)) {
        const float side = static_cast<float>(sprites.cheese.GetWidth());
        for (const Rect& region : meshes.goalRegions) {
            const Rect square = CenteredSquare(region, side);
            const glm::vec2 size = square.halfSize * 2.0f;
            DrawTextured(shader, quad, SpriteBillboard(glm::vec3(square.center, 0.0f), size, pose.eye, 0.0f),
                         *cheese, glm::vec3(1.0f));
        }
    }
    if (!race) return;

    for (const Trap& trap : race->GetTraps()) {
        const Rect r = race->GetTrapRect(trap);
        DrawModel(shader, quad, FlatRectModel(r, TRAP_LIFT * t), TRAP_COLOR);
        DrawModel(shader, quad, FlatRectModel(Rect{r.center, r.halfSize * 0.45f}, TRAP_MARK_LIFT * t),
                  RatColor(trap.rat) * 0.8f);
    }

    const auto& rats = race->GetRats();
    for (std::size_t i = 0; i < rats.size(); ++i) {
        const Rat& rat = rats[i];
        const Rect body = race->GetRatRect(rat);
        const AnimatedSprite& sprite = sprites.rats[i];
        float top = body.halfSize.y * 2.0f;
        if (const Texture* tex = sprite.FrameAt(RatAnimationTime(rat, i, frame.now))) {
            const Rect drawn = Scaled(body, static_cast<float>(sprite.GetWidth()) / RAT_HITBOX_PIXELS);
            const glm::vec2 size = drawn.halfSize * 2.0f;
            // A margem transparente abaixo da hitbox fica sob o chão: o pé encosta no piso
            const float padding = drawn.halfSize.y - body.halfSize.y;
            const glm::mat4 model = SpriteBillboard(glm::vec3(body.center, 0.0f), size, pose.eye, padding);
            DrawTextured(shader, quad, model, *tex, RatTint(rat));
            const float upZ = -model[2].z / size.y; // componente vertical do eixo "cima" do sprite
            top = model[3].z + upZ * (size.y * 0.5f - padding); // topo da hitbox desenhada
        } else {
            DrawModel(shader, quad, SpriteBillboard(glm::vec3(body.center, 0.0f), body.halfSize * 2.0f, pose.eye, 0.0f),
                      rat.IsStunned() ? rat.color * 0.35f : rat.color);
        }
        // Patrocinado: cubo dourado girando sobre a cabeça
        if (game.GetSeason().IsSponsored(static_cast<int>(i))) {
            const float side = body.halfSize.x * 0.5f;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(body.center, top + side * 1.5f));
            model = glm::rotate(model, static_cast<float>(frame.now) * 2.0f, glm::vec3(0.0f, 0.0f, 1.0f));
            model = glm::rotate(model, glm::radians(35.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::scale(model, glm::vec3(side));
            DrawModel(shader, kit.cube, model, SPONSOR_COLOR);
        }
    }
}

CameraPose OverviewCamera(const TileMap& map, float wallHeight, float aspect, double now)
{
    const glm::vec2 arena = map.WorldSize();
    const float yaw = OVERVIEW_SWAY_DEG * static_cast<float>(std::sin(now * OVERVIEW_SWAY_SPEED));
    const float distance = FitOverviewDistance(arena, wallHeight, aspect, SCENE_FOV_Y, yaw, OVERVIEW_PITCH);
    return OrbitPose(glm::vec3(arena * 0.5f, 0.0f), distance, yaw, OVERVIEW_PITCH);
}

float VictoryViewHeight(const glm::vec2& arena, float ratSize)
{
    return std::min(std::max(VICTORY_VIEW_RATS * ratSize, VICTORY_ARENA_FRACTION * std::min(arena.x, arena.y)),
                    std::max(arena.x, arena.y));
}

float VictoryZoomProgress(float secondsSinceWin)
{
    const float t = glm::clamp(secondsSinceWin / VICTORY_ZOOM_SECONDS, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t); // smoothstep: sai e chega devagar
}

CameraPose VictoryCamera(const glm::vec2& winner, float viewHeight, float aspect, const glm::vec2& ndc,
                         float secondsSinceWin)
{
    // Distância em que a altura de vista cabe no campo vertical
    const float distance = viewHeight / (2.0f * std::tan(glm::radians(SCENE_FOV_Y * 0.5f)));
    const glm::vec3 focus(winner, 0.0f);
    const CameraPose orbit = OrbitPose(focus, distance, VICTORY_ORBIT_SPEED * secondsSinceWin, VICTORY_PITCH);
    return AimAt(orbit.eye, focus, ndc, SCENE_FOV_Y, aspect);
}

CameraPose MixPoses(const CameraPose& a, const CameraPose& b, float t)
{
    return CameraPose{glm::mix(a.eye, b.eye, t), glm::mix(a.target, b.target, t)};
}
