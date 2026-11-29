// Testes dos geradores de geometria (não precisam de contexto OpenGL).
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

#include <glm/glm.hpp>

#include "Primitives.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++checks;                                                                   \
        if (!(cond)) {                                                              \
            ++failures;                                                             \
            std::fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                           \
    } while (0)

bool Near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) < eps; }
bool Near(const glm::vec3& a, const glm::vec3& b) { return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z); }

// Invariantes válidos para qualquer malha gerada.
void CheckWellFormed(const MeshData& m)
{
    CHECK(m.indices.size() % 3 == 0);
    for (std::uint32_t i : m.indices) CHECK(i < m.vertices.size());

    for (const Vertex& v : m.vertices) {
        CHECK(Near(glm::length(v.normal), 1.0f));
        CHECK(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z));
    }

    // Ordem anti-horária: a normal geométrica de cada triângulo aponta para o
    // mesmo lado da normal dos seus vértices (garante culling correto).
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const Vertex& a = m.vertices[m.indices[t]];
        const Vertex& b = m.vertices[m.indices[t + 1]];
        const Vertex& c = m.vertices[m.indices[t + 2]];
        glm::vec3 faceNormal = glm::cross(b.position - a.position, c.position - a.position);
        CHECK(glm::length(faceNormal) > 0.0f); // não degenerado
        faceNormal = glm::normalize(faceNormal);
        CHECK(Near(faceNormal, a.normal));
        CHECK(Near(faceNormal, b.normal));
        CHECK(Near(faceNormal, c.normal));
    }
}

void TestCubeCounts()
{
    MeshData m = primitives::Cube();
    CHECK(m.vertices.size() == 24);
    CHECK(m.indices.size() == 36);
    CheckWellFormed(m);
}

void TestCubeBounds()
{
    const float size = 3.0f;
    MeshData m = primitives::Cube(size);
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const Vertex& v : m.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
        // Todo vértice é um canto do cubo
        CHECK(Near(std::fabs(v.position.x), size * 0.5f));
        CHECK(Near(std::fabs(v.position.y), size * 0.5f));
        CHECK(Near(std::fabs(v.position.z), size * 0.5f));
    }
    CHECK(Near(lo, glm::vec3(-1.5f)));
    CHECK(Near(hi, glm::vec3(1.5f)));
    CheckWellFormed(m);
}

void TestCubeNormalsPointOutward()
{
    MeshData m = primitives::Cube(2.0f);
    // Cada uma das 6 direções aparece em exatamente 4 vértices, e o vértice
    // está do lado da face para onde a normal aponta.
    const glm::vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const glm::vec3& d : dirs) {
        int count = 0;
        for (const Vertex& v : m.vertices) {
            if (Near(v.normal, d)) {
                ++count;
                CHECK(Near(glm::dot(v.position, d), 1.0f));
            }
        }
        CHECK(count == 4);
    }
}

void TestCubeUVs()
{
    MeshData m = primitives::Cube();
    for (const Vertex& v : m.vertices) {
        CHECK(v.uv.x >= 0.0f && v.uv.x <= 1.0f);
        CHECK(v.uv.y >= 0.0f && v.uv.y <= 1.0f);
    }
}

void TestPlane()
{
    MeshData m = primitives::Plane(4.0f, 2.0f, 5.0f);
    CHECK(m.vertices.size() == 4);
    CHECK(m.indices.size() == 6);
    CheckWellFormed(m);
    for (const Vertex& v : m.vertices) {
        CHECK(Near(v.normal, glm::vec3(0.0f, 1.0f, 0.0f)));
        CHECK(Near(v.position.y, 0.0f));
        CHECK(Near(std::fabs(v.position.x), 2.0f));
        CHECK(Near(std::fabs(v.position.z), 1.0f));
        CHECK(Near(v.uv.x, 0.0f) || Near(v.uv.x, 5.0f));
        CHECK(Near(v.uv.y, 0.0f) || Near(v.uv.y, 5.0f));
    }
}

void TestInvalidArguments()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    for (float bad : {0.0f, -1.0f, nan, inf}) {
        MeshData c = primitives::Cube(bad);
        CHECK(c.vertices.empty() && c.indices.empty());
        MeshData p1 = primitives::Plane(bad, 1.0f);
        MeshData p2 = primitives::Plane(1.0f, bad);
        MeshData p3 = primitives::Plane(1.0f, 1.0f, bad);
        CHECK(p1.vertices.empty() && p1.indices.empty());
        CHECK(p2.vertices.empty() && p2.indices.empty());
        CHECK(p3.vertices.empty() && p3.indices.empty());
    }
}

} // namespace

int main()
{
    TestCubeCounts();
    TestCubeBounds();
    TestCubeNormalsPointOutward();
    TestCubeUVs();
    TestPlane();
    TestInvalidArguments();

    std::printf("PrimitivesTest: %d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
