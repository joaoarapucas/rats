#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "CameraRig.h"
#include "Geometry.h"
#include "Mesh.h"
#include "Theme.h"
#include "TileMap.h"

class Game;
class Shader;
class Texture;
struct GameSprites;

// Desenho do mundo (arena, ratos, queijo, armadilhas) nos modos 2D e 3D.
// Tudo aqui exige contexto OpenGL ativo.

// Cor de fundo (fora da arena) quando nenhum rato venceu.
inline const glm::vec3 BORDER_COLOR = theme::WORLD_BORDER;

// Malhas do mapa atual: uma (e uma draw call) por tipo de tile. Tipos ausentes ficam vazios.
struct MapMeshes
{
    Mesh spawn, goal, wall, gate;  // planas, em z = 0 (modo 2D e chão do 3D)
    Mesh wallBlocks, gateBlocks;   // extrudadas (modo 3D)
    float wallHeight = 0.0f;
    float gateHeight = 0.0f;
    std::vector<Rect> goalRegions; // onde o queijo é desenhado

    void Build(const TileMap& map);
};

// Recursos compartilhados pelos passes de desenho.
struct RenderKit
{
    const Shader& shader; // shaders/basic.*
    const Mesh& quad;     // primitives::Plane(1, 1)
    const Mesh& cube;     // primitives::Cube(1)
};

// O que desenhar neste quadro.
struct WorldFrame
{
    const Game& game;
    const MapMeshes& meshes;
    const GameSprites& sprites;
    double now; // segundos, para as animações
};

// Projeção ortográfica que mostra a arena inteira, centralizada, sem distorcer
// (sobra de tela vira borda).
glm::mat4 ArenaProjection(const glm::vec2& arena, float windowAspect);

// Retângulo no plano XY (z = 0, de frente para +Z). O shader precisa estar em uso.
void DrawRect(const Shader& shader, const Mesh& quad, const Rect& rect, const glm::vec3& color);

// Sprite num retângulo de tela (interface), com tinta e opacidade.
void DrawSpriteRect(const RenderKit& kit, const glm::mat4& projection, const Rect& rect, const Texture& texture,
                    const glm::vec3& tint, float alpha);

// Cena 2D (ortográfica), como sempre foi.
void DrawArena2D(const RenderKit& kit, const WorldFrame& frame, const glm::mat4& projection);

// Cena 3D: paredes extrudadas, sprites como billboards cilíndricos. Liga o depth
// test e limpa o depth buffer; deixa o depth test ligado.
void DrawArena3D(const RenderKit& kit, const WorldFrame& frame, const CameraPose& pose, const glm::mat4& projection);

// Campo de visão vertical da câmera 3D, em graus.
constexpr float SCENE_FOV_Y = 45.0f;

// Câmera do modo 3D: a arena inteira vista de cima, inclinada, enquadrada para
// a janela, com um balanço lento de yaw em função do tempo `now` (segundos).
CameraPose OverviewCamera(const TileMap& map, float wallHeight, float aspect, double now);

// Projeção ortográfica a partir de limites (esquerda, direita, baixo, cima).
glm::mat4 OrthoFromBounds(const glm::vec4& bounds);

// Zoom de vitória ------------------------------------------------------------
// Altura de vista (unidades do mundo) com o vencedor em destaque: proporcional
// ao tamanho do rato, nunca menor que uma fração da arena nem maior que ela.
float VictoryViewHeight(const glm::vec2& arena, float ratSize);

// Avanço do zoom em [0, 1], suavizado, `secondsSinceWin` depois da vitória.
float VictoryZoomProgress(float secondsSinceWin);

// Câmera 3D perto do vencedor, girando devagar em volta dele, com ele na posição
// `ndc` da tela (o centro da área livre do painel de resultado).
CameraPose VictoryCamera(const glm::vec2& winner, float viewHeight, float aspect, const glm::vec2& ndc,
                         float secondsSinceWin);

// Interpolação linear de olho e alvo (t em [0, 1]).
CameraPose MixPoses(const CameraPose& a, const CameraPose& b, float t);
