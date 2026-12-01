#include "MapCatalog.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace {

int DifficultyOrder(MapDifficulty difficulty)
{
    switch (difficulty) {
    case MapDifficulty::Simple: return 0;
    case MapDifficulty::Hard: return 1;
    case MapDifficulty::Unspecified: break;
    }
    return 2;
}

std::string Normalize(const std::string& path)
{
    return fs::path(path).lexically_normal().generic_string();
}

} // namespace

std::vector<MapEntry> ListMaps(const std::string& directory, std::vector<std::string>* errors)
{
    std::vector<MapEntry> maps;
    std::error_code ec;
    fs::directory_iterator it(directory, ec);
    if (ec) {
        if (errors) errors->push_back("nao foi possivel listar " + directory + ": " + ec.message());
        return maps;
    }

    std::vector<std::string> files;
    for (const fs::directory_entry& entry : it) {
        std::error_code fileEc;
        if (!entry.is_regular_file(fileEc) || entry.path().extension() != ".txt") continue;
        files.push_back((fs::path(directory) / entry.path().filename()).generic_string());
    }

    for (const std::string& file : files) {
        TileMap map;
        std::string error;
        if (!LoadTileMap(file, map, error)) {
            if (errors) errors->push_back(error);
            continue;
        }
        maps.push_back(MapEntry{file, map.name, map.difficulty});
    }

    std::sort(maps.begin(), maps.end(), [](const MapEntry& a, const MapEntry& b) {
        const int da = DifficultyOrder(a.difficulty), db = DifficultyOrder(b.difficulty);
        if (da != db) return da < db;
        return a.path < b.path;
    });
    return maps;
}

int FindMap(const std::vector<MapEntry>& maps, const std::string& path)
{
    const std::string wanted = Normalize(path);
    for (std::size_t i = 0; i < maps.size(); ++i) {
        if (Normalize(maps[i].path) == wanted) return static_cast<int>(i);
    }
    // Caminhos escritos de formas diferentes (absoluto x relativo) para o mesmo arquivo
    for (std::size_t i = 0; i < maps.size(); ++i) {
        std::error_code ec;
        if (fs::equivalent(maps[i].path, path, ec)) return static_cast<int>(i);
    }
    return -1;
}

int CycleMap(int count, int current, int step)
{
    if (count <= 0) return -1;
    if (current < 0 || current >= count) return step >= 0 ? 0 : count - 1;
    const int next = (current + step) % count;
    return next < 0 ? next + count : next;
}

std::string MapDirectory(const std::string& path)
{
    fs::path parent = fs::path(path).parent_path();
    return parent.empty() ? std::string(".") : parent.generic_string();
}
