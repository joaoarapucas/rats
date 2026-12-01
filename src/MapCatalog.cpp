#include "MapCatalog.h"

#include <algorithm>
#include <filesystem>
#include <random>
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

bool IsTemplateMap(const std::string& path)
{
    return fs::path(path).filename().string() == "template.txt";
}

std::vector<int> PickSeasonMaps(const std::vector<MapDifficulty>& pool, int races, std::uint32_t seed)
{
    const int n = static_cast<int>(pool.size());
    if (n == 0 || races <= 0) return {};
    std::mt19937 rng(seed);
    std::vector<int> order(static_cast<std::size_t>(races), -1);
    std::vector<int> uses(static_cast<std::size_t>(n), 0);

    // Escolhe para a corrida `race` entre os mapas da categoria (Unspecified =
    // qualquer): primeiro os ainda não usados, depois os que não são vizinhos,
    // depois qualquer um da categoria; categoria vazia cai para qualquer mapa.
    auto pick = [&](int race, MapDifficulty wanted) {
        auto matches = [&](int i) {
            return wanted == MapDifficulty::Unspecified || pool[static_cast<std::size_t>(i)] == wanted;
        };
        auto neighbor = [&](int i) {
            for (int r : {race - 1, race + 1})
                if (r >= 0 && r < races && order[static_cast<std::size_t>(r)] == i) return true;
            return false;
        };
        std::vector<int> candidates;
        for (int pass = 0; pass < 3 && candidates.empty(); ++pass) {
            for (int i = 0; i < n; ++i) {
                if (!matches(i)) continue;
                if (pass == 0 && (uses[static_cast<std::size_t>(i)] > 0 || neighbor(i))) continue;
                if (pass == 1 && neighbor(i)) continue;
                candidates.push_back(i);
            }
        }
        if (candidates.empty()) return false;
        std::uniform_int_distribution<std::size_t> dist(0, candidates.size() - 1);
        const int chosen = candidates[dist(rng)];
        order[static_cast<std::size_t>(race)] = chosen;
        ++uses[static_cast<std::size_t>(chosen)];
        return true;
    };

    if (!pick(0, MapDifficulty::Simple)) pick(0, MapDifficulty::Unspecified);
    if (races > 1 && !pick(races - 1, MapDifficulty::Hard)) pick(races - 1, MapDifficulty::Unspecified);
    for (int race = 1; race < races - 1; ++race) pick(race, MapDifficulty::Unspecified);
    return order;
}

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
