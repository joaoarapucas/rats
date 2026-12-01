#include "MapMesh.h"

#include <cmath>
#include <cstdint>

namespace {

// Acrescenta um quad (p0..p3 em ordem anti-horária vista do lado da normal).
void AddQuad(MeshData& data, const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
             const glm::vec3& normal, const glm::vec2& uvMax)
{
    const auto base = static_cast<std::uint32_t>(data.vertices.size());
    data.vertices.push_back({p0, normal, {0.0f, 0.0f}});
    data.vertices.push_back({p1, normal, {uvMax.x, 0.0f}});
    data.vertices.push_back({p2, normal, {uvMax.x, uvMax.y}});
    data.vertices.push_back({p3, normal, {0.0f, uvMax.y}});
    const std::uint32_t quad[6] = {0, 1, 2, 0, 2, 3};
    for (std::uint32_t i : quad) data.indices.push_back(base + i);
}

// Trechos horizontais de tiles `type`, mesclados, como quads em z = `z` com normal +Z.
void AddMergedRows(MeshData& data, const TileMap& map, Tile type, float z)
{
    const glm::vec3 normal(0.0f, 0.0f, 1.0f);
    const float t = map.tileSize;

    for (int y = 0; y < map.height; ++y) {
        int x = 0;
        while (x < map.width) {
            if (map.At(x, y) != type) {
                ++x;
                continue;
            }
            int runStart = x;
            while (x < map.width && map.At(x, y) == type) ++x;
            const float run = static_cast<float>(x - runStart);

            const float left = static_cast<float>(runStart) * t, right = static_cast<float>(x) * t;
            const float bottom = static_cast<float>(y) * t, top = static_cast<float>(y + 1) * t;
            AddQuad(data, {left, bottom, z}, {right, bottom, z}, {right, top, z}, {left, top, z}, normal, {run, 1.0f});
        }
    }
}

// true se a célula vizinha "esconde" a face lateral: está na grade e é do mesmo tipo.
bool CoversSide(const TileMap& map, int x, int y, Tile type)
{
    if (x < 0 || y < 0 || x >= map.width || y >= map.height) return false;
    return map.At(x, y) == type;
}

} // namespace

MeshData BuildTileMesh(const TileMap& map, Tile type)
{
    MeshData data;
    AddMergedRows(data, map, type, 0.0f);
    return data;
}

MeshData BuildTileBlocks(const TileMap& map, Tile type, float height)
{
    MeshData data;
    if (!(height > 0.0f) || !std::isfinite(height)) return data;
    AddMergedRows(data, map, type, height);

    const float t = map.tileSize;
    const float h = height;
    const glm::vec2 sideUv(1.0f, h / t);
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            if (map.At(x, y) != type) continue;
            const float l = static_cast<float>(x) * t, r = static_cast<float>(x + 1) * t;
            const float b = static_cast<float>(y) * t, tp = static_cast<float>(y + 1) * t;
            // Cada face é listada da esquerda para a direita de quem a olha de fora, de baixo para cima.
            if (!CoversSide(map, x, y - 1, type)) // sul (-Y)
                AddQuad(data, {l, b, 0}, {r, b, 0}, {r, b, h}, {l, b, h}, {0, -1, 0}, sideUv);
            if (!CoversSide(map, x, y + 1, type)) // norte (+Y)
                AddQuad(data, {r, tp, 0}, {l, tp, 0}, {l, tp, h}, {r, tp, h}, {0, 1, 0}, sideUv);
            if (!CoversSide(map, x + 1, y, type)) // leste (+X)
                AddQuad(data, {r, b, 0}, {r, tp, 0}, {r, tp, h}, {r, b, h}, {1, 0, 0}, sideUv);
            if (!CoversSide(map, x - 1, y, type)) // oeste (-X)
                AddQuad(data, {l, tp, 0}, {l, b, 0}, {l, b, h}, {l, tp, h}, {-1, 0, 0}, sideUv);
        }
    }
    return data;
}
