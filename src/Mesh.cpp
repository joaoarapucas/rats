#include "Mesh.h"

#include <utility>

Mesh::~Mesh()
{
    Clear();
}

Mesh::Mesh(Mesh&& other) noexcept
    : VAO(std::exchange(other.VAO, 0)),
      VBO(std::exchange(other.VBO, 0)),
      IBO(std::exchange(other.IBO, 0)),
      indexCount(std::exchange(other.indexCount, 0))
{
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other) {
        Clear();
        VAO = std::exchange(other.VAO, 0);
        VBO = std::exchange(other.VBO, 0);
        IBO = std::exchange(other.IBO, 0);
        indexCount = std::exchange(other.indexCount, 0);
    }
    return *this;
}

bool Mesh::Create(const MeshData& data)
{
    return Create(data.vertices.data(), data.vertices.size(), data.indices.data(), data.indices.size());
}

bool Mesh::Create(const Vertex* vertices, std::size_t vertexCount,
                  const std::uint32_t* indices, std::size_t indicesCount)
{
    Clear();
    if (!vertices || !indices || vertexCount == 0 || indicesCount == 0) return false;

    indexCount = static_cast<GLsizei>(indicesCount);

    glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);

    glGenBuffers(1, &VBO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertexCount * sizeof(Vertex)),
                 vertices, GL_STATIC_DRAW);

    // O binding do IBO fica gravado no VAO
    glGenBuffers(1, &IBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indicesCount * sizeof(std::uint32_t)),
                 indices, GL_STATIC_DRAW);

    const GLsizei stride = sizeof(Vertex);
    // location 0: posição
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(0);
    // location 1: normal
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(1);
    // location 2: coordenada de textura
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(2);

    // Desvincula o VAO antes do IBO, senão o IBO seria removido do VAO
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void Mesh::Render() const
{
    if (indexCount == 0) return;
    glBindVertexArray(VAO);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void Mesh::Clear()
{
    if (IBO) glDeleteBuffers(1, &IBO);
    if (VBO) glDeleteBuffers(1, &VBO);
    if (VAO) glDeleteVertexArrays(1, &VAO);
    IBO = VBO = VAO = 0;
    indexCount = 0;
}
