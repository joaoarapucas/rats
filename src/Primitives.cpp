#include "Primitives.h"

#include <cmath>
#include <cstdint>

namespace primitives {

namespace {

bool IsPositiveFinite(float value)
{
    return std::isfinite(value) && value > 0.0f;
}

// Adiciona um quadrilátero a partir do centro, da normal e dos eixos u/v da face.
// Com cross(u, v) == normal, os vértices (-u-v, +u-v, +u+v, -u+v) ficam em
// ordem anti-horária vistos do lado para onde a normal aponta.
void AddQuad(MeshData& data, const glm::vec3& center, const glm::vec3& normal,
             const glm::vec3& u, const glm::vec3& v, float uvMax)
{
    const auto base = static_cast<std::uint32_t>(data.vertices.size());

    data.vertices.push_back({center - u - v, normal, {0.0f,  0.0f}});
    data.vertices.push_back({center + u - v, normal, {uvMax, 0.0f}});
    data.vertices.push_back({center + u + v, normal, {uvMax, uvMax}});
    data.vertices.push_back({center - u + v, normal, {0.0f,  uvMax}});

    const std::uint32_t quad[6] = {0, 1, 2, 0, 2, 3};
    for (std::uint32_t i : quad) data.indices.push_back(base + i);
}

} // namespace

MeshData Cube(float size)
{
    MeshData data;
    if (!IsPositiveFinite(size)) return data;

    const float h = size * 0.5f;
    data.vertices.reserve(24);
    data.indices.reserve(36);

    //            centro               normal              u (cross(u, v) == normal)  v
    AddQuad(data, { 0.0f, 0.0f,  h}, { 0.0f,  0.0f,  1.0f}, { h, 0.0f, 0.0f}, {0.0f, h, 0.0f}, 1.0f); // +Z
    AddQuad(data, { 0.0f, 0.0f, -h}, { 0.0f,  0.0f, -1.0f}, {-h, 0.0f, 0.0f}, {0.0f, h, 0.0f}, 1.0f); // -Z
    AddQuad(data, { h, 0.0f, 0.0f},  { 1.0f,  0.0f,  0.0f}, {0.0f, 0.0f, -h}, {0.0f, h, 0.0f}, 1.0f); // +X
    AddQuad(data, {-h, 0.0f, 0.0f},  {-1.0f,  0.0f,  0.0f}, {0.0f, 0.0f,  h}, {0.0f, h, 0.0f}, 1.0f); // -X
    AddQuad(data, {0.0f,  h, 0.0f},  { 0.0f,  1.0f,  0.0f}, { h, 0.0f, 0.0f}, {0.0f, 0.0f, -h}, 1.0f); // +Y
    AddQuad(data, {0.0f, -h, 0.0f},  { 0.0f, -1.0f,  0.0f}, { h, 0.0f, 0.0f}, {0.0f, 0.0f,  h}, 1.0f); // -Y
    return data;
}

MeshData Plane(float width, float depth, float uvRepeat)
{
    MeshData data;
    if (!IsPositiveFinite(width) || !IsPositiveFinite(depth) || !IsPositiveFinite(uvRepeat)) return data;

    data.vertices.reserve(4);
    data.indices.reserve(6);

    // u = +X, v = -Z  =>  cross(u, v) = +Y
    AddQuad(data, glm::vec3(0.0f), {0.0f, 1.0f, 0.0f},
            {width * 0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, -depth * 0.5f}, uvRepeat);
    return data;
}

} // namespace primitives
