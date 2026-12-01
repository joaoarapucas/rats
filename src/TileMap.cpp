#include "TileMap.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <queue>
#include <sstream>
#include <utility>

namespace {

constexpr int MAX_DIMENSION = 1024;

std::string Trim(const std::string& s)
{
    const char* ws = " \t\r\n";
    std::size_t begin = s.find_first_not_of(ws);
    if (begin == std::string::npos) return "";
    std::size_t end = s.find_last_not_of(ws);
    return s.substr(begin, end - begin + 1);
}

std::string LineError(std::size_t lineIndex, const std::string& message)
{
    return "linha " + std::to_string(lineIndex + 1) + ": " + message;
}

bool CharToTile(char c, Tile& tile)
{
    switch (c) {
    case '#': tile = Tile::Wall; return true;
    case '.':
    case ' ': tile = Tile::Floor; return true;
    case 'S': tile = Tile::Spawn; return true;
    case 'G': tile = Tile::Goal; return true;
    case '=': tile = Tile::Gate; return true;
    default: return false;
    }
}

bool ParseFloat(const std::string& text, float& out)
{
    if (text.empty()) return false;
    char* end = nullptr;
    out = std::strtof(text.c_str(), &end);
    return *end == '\0' && std::isfinite(out);
}

} // namespace

float DurationWindow::Distance(float seconds) const
{
    if (seconds < min) return min - seconds;
    if (seconds > max) return seconds - max;
    return 0.0f;
}

bool ParseDurationWindow(const std::string& text, DurationWindow& out, std::string& error)
{
    const std::string t = Trim(text);
    std::size_t dash = t.find('-', 1); // ignora um sinal no início; negativos são recusados abaixo
    float lo = 0.0f, hi = 0.0f;
    if (dash == std::string::npos || !ParseFloat(Trim(t.substr(0, dash)), lo) ||
        !ParseFloat(Trim(t.substr(dash + 1)), hi)) {
        error = "duracao deve ter o formato MIN-MAX em segundos (ex.: 90-150)";
        return false;
    }
    if (lo <= 0.0f || lo > hi) {
        error = "duracao exige 0 < MIN <= MAX";
        return false;
    }
    out.min = lo;
    out.max = hi;
    return true;
}

const char* DifficultyName(MapDifficulty difficulty)
{
    switch (difficulty) {
    case MapDifficulty::Simple: return "simples";
    case MapDifficulty::Hard: return "dificil";
    case MapDifficulty::Unspecified: break;
    }
    return "sem categoria";
}

bool ParseDifficulty(const std::string& text, MapDifficulty& out)
{
    std::string t = Trim(text);
    std::transform(t.begin(), t.end(), t.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (t == "simple" || t == "simples") {
        out = MapDifficulty::Simple;
        return true;
    }
    if (t == "hard" || t == "dificil") {
        out = MapDifficulty::Hard;
        return true;
    }
    return false;
}

Tile TileMap::At(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width || y >= height) return Tile::Wall;
    return tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
}

bool TileMap::IsSolid(int x, int y, bool gateClosed) const
{
    Tile t = At(x, y);
    return t == Tile::Wall || (gateClosed && t == Tile::Gate);
}

Rect TileMap::TileRect(int x, int y) const
{
    float half = tileSize * 0.5f;
    return {{(static_cast<float>(x) + 0.5f) * tileSize, (static_cast<float>(y) + 0.5f) * tileSize}, glm::vec2(half)};
}

glm::ivec2 TileMap::CellAt(const glm::vec2& point) const
{
    return {static_cast<int>(std::floor(point.x / tileSize)), static_cast<int>(std::floor(point.y / tileSize))};
}

std::vector<glm::ivec2> TileMap::CellsOfType(Tile type) const
{
    std::vector<glm::ivec2> cells;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (At(x, y) == type) cells.push_back({x, y});
    return cells;
}

std::vector<Rect> TileMap::Regions(Tile type) const
{
    std::vector<Rect> regions;
    std::vector<bool> seen(tiles.size(), false);
    std::vector<glm::ivec2> stack;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t start = static_cast<std::size_t>(y) * width + x;
            if (seen[start] || tiles[start] != type) continue;
            glm::ivec2 lo(x, y), hi(x, y);
            seen[start] = true;
            stack.assign(1, {x, y});
            while (!stack.empty()) {
                const glm::ivec2 c = stack.back();
                stack.pop_back();
                lo = glm::min(lo, c);
                hi = glm::max(hi, c);
                const glm::ivec2 neighbors[] = {{c.x + 1, c.y}, {c.x - 1, c.y}, {c.x, c.y + 1}, {c.x, c.y - 1}};
                for (const glm::ivec2& n : neighbors) {
                    if (n.x < 0 || n.y < 0 || n.x >= width || n.y >= height) continue;
                    const std::size_t k = static_cast<std::size_t>(n.y) * width + n.x;
                    if (seen[k] || tiles[k] != type) continue;
                    seen[k] = true;
                    stack.push_back(n);
                }
            }
            const glm::vec2 min = glm::vec2(lo) * tileSize;
            const glm::vec2 max = glm::vec2(hi + 1) * tileSize;
            regions.push_back(Rect{(min + max) * 0.5f, (max - min) * 0.5f});
        }
    }
    return regions;
}

int TileMap::Count(Tile type) const
{
    int n = 0;
    for (Tile t : tiles) n += (t == type);
    return n;
}

bool ParseTileMap(const std::string& text, TileMap& out, std::string& error)
{
    std::vector<std::string> lines;
    {
        std::istringstream stream(text);
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }

    TileMap map;
    std::size_t i = 0;
    bool separatorFound = false;
    for (; i < lines.size(); ++i) {
        std::string line = lines[i];
        std::size_t comment = line.find('#');
        if (comment != std::string::npos) line.erase(comment);
        line = Trim(line);
        if (line.empty() || line[0] == ';') continue;
        if (line == "---") {
            separatorFound = true;
            ++i;
            break;
        }
        std::size_t colon = line.find(':');
        if (colon == std::string::npos) {
            error = LineError(i, "esperado 'chave: valor' ou '---'");
            return false;
        }
        std::string key = Trim(line.substr(0, colon));
        std::string value = Trim(line.substr(colon + 1));
        if (key == "name") {
            map.name = value;
        } else if (key == "tile") {
            char* end = nullptr;
            float t = std::strtof(value.c_str(), &end);
            if (value.empty() || *end != '\0' || !std::isfinite(t) || t <= 0.0f) {
                error = LineError(i, "tile deve ser um numero positivo");
                return false;
            }
            map.tileSize = t;
        } else if (key == "difficulty") {
            if (!ParseDifficulty(value, map.difficulty)) {
                error = LineError(i, "difficulty deve ser 'simple' ou 'hard'");
                return false;
            }
        } else if (key == "duration") {
            std::string durationError;
            if (!ParseDurationWindow(value, map.duration, durationError)) {
                error = LineError(i, durationError);
                return false;
            }
            map.hasDuration = true;
        } else {
            error = LineError(i, "chave desconhecida '" + key + "'");
            return false;
        }
    }
    if (!separatorFound) {
        error = "separador '---' entre o cabecalho e a grade nao encontrado";
        return false;
    }

    // Linhas vazias no fim do arquivo não fazem parte da grade
    std::size_t gridBegin = i, gridEnd = lines.size();
    while (gridEnd > gridBegin && lines[gridEnd - 1].empty()) --gridEnd;

    std::size_t rows = gridEnd - gridBegin;
    std::size_t cols = 0;
    for (std::size_t r = gridBegin; r < gridEnd; ++r) cols = std::max(cols, lines[r].size());
    if (rows == 0 || cols == 0) {
        error = "grade vazia";
        return false;
    }
    if (rows > MAX_DIMENSION || cols > MAX_DIMENSION) {
        error = "grade maior que " + std::to_string(MAX_DIMENSION) + " tiles";
        return false;
    }

    map.width = static_cast<int>(cols);
    map.height = static_cast<int>(rows);
    map.tiles.assign(rows * cols, Tile::Floor);
    for (std::size_t r = gridBegin; r < gridEnd; ++r) {
        const std::string& line = lines[r];
        // A primeira linha do texto é o topo (maior y)
        std::size_t y = rows - 1 - (r - gridBegin);
        for (std::size_t x = 0; x < line.size(); ++x) {
            Tile tile;
            if (!CharToTile(line[x], tile)) {
                error = LineError(r, std::string("caractere invalido '") + line[x] + "' na coluna " +
                                         std::to_string(x + 1));
                return false;
            }
            map.tiles[y * cols + x] = tile;
        }
    }

    if (map.Count(Tile::Spawn) == 0) {
        error = "mapa sem area de spawn ('S')";
        return false;
    }
    if (map.Count(Tile::Goal) == 0) {
        error = "mapa sem objetivo ('G')";
        return false;
    }

    out = std::move(map);
    return true;
}

bool LoadTileMap(const std::string& path, TileMap& out, std::string& error)
{
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        error = "nao foi possivel abrir " + path;
        return false;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    if (!ParseTileMap(ss.str(), out, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

std::string CheckReachable(const TileMap& map, float ratSize)
{
    if (!std::isfinite(ratSize) || ratSize <= 0.0f) return "tamanho do rato invalido";

    // Um rato de aresta ratSize sempre cabe num bloco de k x k tiles livres
    const int k = std::max(1, static_cast<int>(std::ceil(ratSize / map.tileSize - 1e-4f)));
    const int bw = map.width - k + 1, bh = map.height - k + 1;
    if (bw <= 0 || bh <= 0) return "mapa menor que o rato";

    auto blockFree = [&](int bx, int by) {
        for (int y = by; y < by + k; ++y)
            for (int x = bx; x < bx + k; ++x)
                if (map.IsSolid(x, y, false)) return false;
        return true;
    };
    auto blockHas = [&](int bx, int by, Tile type) {
        for (int y = by; y < by + k; ++y)
            for (int x = bx; x < bx + k; ++x)
                if (map.At(x, y) == type) return true;
        return false;
    };

    std::vector<char> visited(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0);
    std::queue<glm::ivec2> frontier;
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            if (blockFree(bx, by) && blockHas(bx, by, Tile::Spawn)) {
                visited[static_cast<std::size_t>(by * bw + bx)] = 1;
                frontier.push({bx, by});
            }
        }
    }
    if (frontier.empty()) return "nenhum ponto do spawn tem espaco para um rato";

    const glm::ivec2 steps[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (!frontier.empty()) {
        glm::ivec2 b = frontier.front();
        frontier.pop();
        if (blockHas(b.x, b.y, Tile::Goal)) return "";
        for (const glm::ivec2& s : steps) {
            glm::ivec2 n = b + s;
            if (n.x < 0 || n.y < 0 || n.x >= bw || n.y >= bh) continue;
            std::size_t idx = static_cast<std::size_t>(n.y * bw + n.x);
            if (visited[idx] || !blockFree(n.x, n.y)) continue;
            visited[idx] = 1;
            frontier.push(n);
        }
    }
    return "nao ha caminho largo o bastante do spawn ate o objetivo";
}

std::vector<int> GoalDistances(const TileMap& map)
{
    const std::size_t count = static_cast<std::size_t>(map.width) * static_cast<std::size_t>(map.height);
    std::vector<int> dist(count, -1);
    auto index = [&](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(map.width) +
                                            static_cast<std::size_t>(x); };

    std::queue<glm::ivec2> frontier;
    for (const glm::ivec2& c : map.CellsOfType(Tile::Goal)) {
        dist[index(c.x, c.y)] = 0;
        frontier.push(c);
    }
    const glm::ivec2 steps[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (!frontier.empty()) {
        const glm::ivec2 c = frontier.front();
        frontier.pop();
        const int next = dist[index(c.x, c.y)] + 1;
        for (const glm::ivec2& s : steps) {
            const glm::ivec2 n = c + s;
            if (n.x < 0 || n.y < 0 || n.x >= map.width || n.y >= map.height) continue;
            if (map.IsSolid(n.x, n.y, false) || dist[index(n.x, n.y)] >= 0) continue;
            dist[index(n.x, n.y)] = next;
            frontier.push(n);
        }
    }
    return dist;
}
