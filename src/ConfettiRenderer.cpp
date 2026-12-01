#include "ConfettiRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <glm/gtc/matrix_transform.hpp>

ConfettiRenderer::~ConfettiRenderer()
{
    Clear();
}

void ConfettiRenderer::Clear()
{
    if (instanceVbo) glDeleteBuffers(1, &instanceVbo);
    if (cornerVbo) glDeleteBuffers(1, &cornerVbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = cornerVbo = instanceVbo = 0;
    shader.Clear();
}

bool ConfettiRenderer::Initialize(const char* vertexPath, const char* fragmentPath)
{
    Clear();
    if (!shader.CreateFromFile(vertexPath, fragmentPath)) return false;

    // Cantos do quad unitário centrado na origem, em ordem de triangle strip
    const float corners[] = {-0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glGenBuffers(1, &cornerVbo);
    glBindBuffer(GL_ARRAY_BUFFER, cornerVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    // Buffer de instâncias com capacidade fixa; o conteúdo muda a cada quadro
    glGenBuffers(1, &instanceVbo);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(ConfettiSystem::MAX_PIECES * sizeof(Instance)), nullptr,
                 GL_DYNAMIC_DRAW);
    const GLsizei stride = sizeof(Instance);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(offsetof(Instance, positionAngleFlip)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Instance, size)));
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Instance, color)));
    for (GLuint location = 1; location <= 3; ++location) {
        glEnableVertexAttribArray(location);
        glVertexAttribDivisor(location, 1); // avança uma vez por instância, não por vértice
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    instances.reserve(ConfettiSystem::MAX_PIECES);
    return true;
}

void ConfettiRenderer::Draw(const std::vector<ConfettiPiece>& pieces, const glm::vec2& screen)
{
    if (!vao || pieces.empty() || screen.x <= 0.0f || screen.y <= 0.0f) return;

    instances.clear();
    const std::size_t count = std::min<std::size_t>(pieces.size(), ConfettiSystem::MAX_PIECES);
    for (std::size_t i = 0; i < count; ++i) {
        const ConfettiPiece& p = pieces[i];
        instances.push_back({glm::vec4(p.position, p.angle, std::cos(p.flipPhase)), p.size, p.color});
    }

    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(instances.size() * sizeof(Instance)),
                    instances.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    // O verso do papel (flip negativo) espelha o quad: sem culling para ele aparecer
    const GLboolean culling = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    shader.Use();
    shader.SetMat4("projection", glm::ortho(0.0f, screen.x, 0.0f, screen.y, -1.0f, 1.0f));
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(instances.size()));
    glBindVertexArray(0);
    glUseProgram(0);

    if (culling) glEnable(GL_CULL_FACE);
}
