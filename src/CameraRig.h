#pragma once

#include <vector>

#include <glm/glm.hpp>

// Câmera do modo 3D (sem OpenGL, testável sem contexto).
//
// O mundo do jogo fica no plano XY (o mesmo do modo 2D) e a altura cresce em +Z.
// yaw = 0 põe a câmera ao sul do foco olhando para +Y, de modo que a tela 3D tem
// a mesma orientação do minimapa 2D; yaw positivo gira a câmera no sentido
// anti-horário visto de cima. pitch é o ângulo acima do horizonte.

struct CameraPose
{
    glm::vec3 eye{0.0f, -1.0f, 1.0f};
    glm::vec3 target{0.0f};
};

// glm::lookAt com up = +Z.
glm::mat4 ViewMatrix(const CameraPose& pose);

// Projeção perspectiva para a cena: fovY em graus, near/far proporcionais à
// distância da câmera ao foco e ao tamanho da arena (cobre a arena inteira).
glm::mat4 SceneProjection(float fovYDeg, float aspect, float cameraDistance, const glm::vec2& arena);

// Câmera a `distance` do foco, olhando para ele.
CameraPose OrbitPose(const glm::vec3& focus, float distance, float yawDeg, float pitchDeg);

// Menor distância (com tolerância de busca de 0.1%) em que os cantos da arena,
// no chão e na altura `height`, cabem em [-margin, margin] do NDC, com a câmera
// orbitando o centro da arena. aspect, fovY e margin devem ser positivos.
float FitOverviewDistance(const glm::vec2& arena, float height, float aspect, float fovYDeg, float yawDeg,
                          float pitchDeg, float margin = 0.95f);

// Câmera em `eye` (sem rolagem: o "cima" da tela fica no plano vertical) mirada de
// modo que `point` apareça na posição `ndc` da tela ([-1, 1]^2, (0, 0) = centro),
// para a projeção perspectiva de campo vertical fovY e aspecto `aspect`. Usada
// no zoom de vitória para pôr o vencedor fora do painel de resultado.
// `point` não pode estar exatamente acima ou abaixo de `eye`.
CameraPose AimAt(const glm::vec3& eye, const glm::vec3& point, const glm::vec2& ndc, float fovYDeg, float aspect);

// Limites (esquerda, direita, baixo, cima) de uma projeção ortográfica que mostra
// a arena inteira, centralizada, sem distorcer (sobra de tela vira borda).
glm::vec4 ArenaBounds(const glm::vec2& arena, float aspect);

// Limites de uma projeção ortográfica com `viewHeight` unidades de altura na
// qual `point` aparece na posição `ndc` da tela (zoom de vitória no modo 2D).
glm::vec4 FocusBounds(const glm::vec2& point, float viewHeight, float aspect, const glm::vec2& ndc);

// true se todos os pontos ficam na frente da câmera e dentro de [-margin, margin] no NDC.
bool PointsInView(const std::vector<glm::vec3>& points, const glm::mat4& viewProjection, float margin);

// Matriz de modelo de um billboard para o quad primitives::Plane (XZ, normal +Y,
// v = -Z), com a base (centro da aresta de baixo) em `base` e tamanho `size`
// (largura, altura). A face gira em torno de Z para ficar de frente para a
// câmera no plano horizontal (billboard cilíndrico, como as árvores do Mario 64).
// `lean` em [0, 1] ainda inclina o sprite para trás, em torno da aresta de baixo,
// por essa fração do ângulo de elevação da câmera: 0 = de pé, 1 = perpendicular
// à direção de visão (billboard esférico, sem achatar quando visto de cima).
// Com a câmera exatamente acima, a face aponta para -Y antes da inclinação.
glm::mat4 BillboardModel(const glm::vec3& base, const glm::vec2& size, const glm::vec3& eye, float lean = 0.0f);
