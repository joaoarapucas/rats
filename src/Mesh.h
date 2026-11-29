#pragma once

#include <cstddef>
#include <cstdint>

#include <glad/glad.h>

#include "Vertex.h"

// Malha indexada na GPU (VAO + VBO + IBO), no layout definido em Vertex.h.
// Todos os métodos que tocam OpenGL exigem um contexto ativo, inclusive o
// destrutor: a malha deve ser destruída antes da janela.
class Mesh
{
public:
    Mesh() = default;
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    // Transfere a posse dos objetos OpenGL; a origem fica vazia.
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    // Envia a geometria à GPU, substituindo a anterior (se houver).
    // Retorna false (malha vazia) se não houver vértices ou índices.
    bool Create(const Vertex* vertices, std::size_t vertexCount,
                const std::uint32_t* indices, std::size_t indicesCount);
    bool Create(const MeshData& data);

    void Render() const;
    void Clear();

    bool IsEmpty() const { return indexCount == 0; }
    GLsizei GetIndexCount() const { return indexCount; }

private:
    GLuint VAO = 0, VBO = 0, IBO = 0;
    GLsizei indexCount = 0;
};
