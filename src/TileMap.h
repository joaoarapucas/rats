#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Geometry.h"

// Faixa de duração aceitável de uma corrida, em segundos.
struct DurationWindow
{
    float min = 90.0f;
    float max = 150.0f;

    bool Contains(float seconds) const { return seconds >= min && seconds <= max; }
    // Distância até a faixa (0 se estiver dentro).
    float Distance(float seconds) const;
};

// Formato "MIN-MAX" em segundos (ex.: "90-150", "5.5-20"). Exige valores finitos
// e 0 < MIN <= MAX. Em caso de erro retorna false e preenche `error`.
bool ParseDurationWindow(const std::string& text, DurationWindow& out, std::string& error);

// Mapa da corrida: grade de tiles quadrados (sem OpenGL, testável sem contexto).
//
// Coordenadas: a célula (0, 0) é a do canto inferior esquerdo e ocupa
// [0, tileSize) x [0, tileSize) no mundo; Y cresce para cima.
//
// Formato do arquivo (texto):
//
//     name: Map 1 Test 1
//     tile: 16
//     ---
//     ##########
//     #SS==...G#
//     ##########
//
// Cabeçalho "chave: valor" até a linha "---" (chaves: name, tile, duration, difficulty). No cabeçalho,
// linhas vazias ou iniciadas por ';' são ignoradas e '#' inicia comentário.
// A primeira linha da grade é o topo da tela. Legenda:
//     '#' parede   '.' ou ' ' chão   'S' spawn   'G' objetivo
//     '=' portão (sólido apenas enquanto a largada está fechada)
// Linhas curtas são completadas com chão; fora da grade é sempre parede.
enum class Tile : std::uint8_t { Floor, Wall, Spawn, Goal, Gate };

// Categoria do mapa (chave "difficulty": simple/simples ou hard/dificil).
enum class MapDifficulty : std::uint8_t { Unspecified, Simple, Hard };

// "simples", "dificil" ou "sem categoria".
const char* DifficultyName(MapDifficulty difficulty);

// Aceita "simple"/"simples" e "hard"/"dificil" (sem diferenciar maiúsculas).
bool ParseDifficulty(const std::string& text, MapDifficulty& out);

struct TileMap
{
    std::string name;
    MapDifficulty difficulty = MapDifficulty::Unspecified;
    bool hasDuration = false;   // chave "duration" presente no cabeçalho
    DurationWindow duration;
    float tileSize = 16.0f;
    int width = 0;
    int height = 0;
    std::vector<Tile> tiles; // tiles[y * width + x], y = 0 é a linha de baixo

    // Fora da grade retorna Wall.
    Tile At(int x, int y) const;
    bool IsSolid(int x, int y, bool gateClosed) const;

    glm::vec2 WorldSize() const { return {width * tileSize, height * tileSize}; }
    Rect TileRect(int x, int y) const;
    // Célula que contém o ponto do mundo (pode estar fora da grade).
    glm::ivec2 CellAt(const glm::vec2& point) const;

    std::vector<glm::ivec2> CellsOfType(Tile type) const;
    // Retângulo envolvente (no mundo) de cada grupo de tiles `type` ligados
    // pelos lados, na ordem da sua célula mais baixa e mais à esquerda.
    std::vector<Rect> Regions(Tile type) const;
    int Count(Tile type) const;
};

// Interpreta o texto do mapa. Em caso de erro retorna false e preenche `error`
// com "linha N: motivo"; `out` só é alterado em caso de sucesso.
bool ParseTileMap(const std::string& text, TileMap& out, std::string& error);
bool LoadTileMap(const std::string& path, TileMap& out, std::string& error);

// Verifica se um rato de aresta `ratSize` consegue ir do spawn ao objetivo com o
// portão aberto (busca em largura sobre blocos de tiles livres do tamanho do rato).
// Retorna string vazia se houver caminho; caso contrário, o motivo.
std::string CheckReachable(const TileMap& map, float ratSize);

// Distância (em passos de célula, 4 vizinhos) de cada célula até o tile de objetivo
// mais próximo, andando por células não sólidas com o portão aberto. Índice
// [y * width + x]; objetivo = 0; inalcançável ou parede = -1.
std::vector<int> GoalDistances(const TileMap& map);
