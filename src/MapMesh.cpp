#include "MapMesh.h"

#include <cstdint>

MeshData BuildTileMesh(const TileMap& map, Tile type)
{
    MeshData data;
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
            const auto base = static_cast<std::uint32_t>(data.vertices.size());

            data.vertices.push_back({{left, bottom, 0.0f}, normal, {0.0f, 0.0f}});
            data.vertices.push_back({{right, bottom, 0.0f}, normal, {run, 0.0f}});
            data.vertices.push_back({{right, top, 0.0f}, normal, {run, 1.0f}});
            data.vertices.push_back({{left, top, 0.0f}, normal, {0.0f, 1.0f}});

            const std::uint32_t quad[6] = {0, 1, 2, 0, 2, 3};
            for (std::uint32_t i : quad) data.indices.push_back(base + i);
        }
    }
    return data;
}
