#pragma once

#include <vector>

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "Confetti.h"
#include "Shader.h"

// Desenha o confete com instancing: um quad (4 cantos, triangle strip) e um
// buffer de instâncias com posição, ângulo, giro do papel, tamanho e cor de cada
// papel, atualizado a cada quadro. Uma única draw call para todos os papéis.
// Exige contexto OpenGL ativo (inclusive no destrutor).
class ConfettiRenderer
{
public:
    ConfettiRenderer() = default;
    ~ConfettiRenderer();

    ConfettiRenderer(const ConfettiRenderer&) = delete;
    ConfettiRenderer& operator=(const ConfettiRenderer&) = delete;

    bool Initialize(const char* vertexPath, const char* fragmentPath);

    // Em pixels de tela (origem embaixo à esquerda). Deixa o programa desvinculado.
    void Draw(const std::vector<ConfettiPiece>& pieces, const glm::vec2& screen);

private:
    struct Instance
    {
        glm::vec4 positionAngleFlip; // x, y, ângulo, cos(flipPhase)
        glm::vec2 size;
        glm::vec3 color;
    };

    void Clear();

    Shader shader;
    GLuint vao = 0, cornerVbo = 0, instanceVbo = 0;
    std::vector<Instance> instances;
};
