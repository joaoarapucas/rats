#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Formato de vértice usado por todas as malhas.
// As locations dos atributos no vertex shader seguem a ordem dos campos:
//   location 0: position
//   location 1: normal
//   location 2: uv
struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// Geometria em memória (CPU), antes de ser enviada à GPU por Mesh::Create.
// Não depende de OpenGL, portanto pode ser gerada e testada sem contexto.
struct MeshData
{
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices; // triângulos, ordem anti-horária = face frontal
};
