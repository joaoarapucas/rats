#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "TileMap.h"

// Catálogo dos mapas de uma pasta (sem OpenGL, testável sem contexto).
//
// Usado pelo modo debug para alternar entre os mapas com uma tecla. A ordem é
// estável: simples, depois difíceis, depois sem categoria; dentro de cada grupo,
// pelo nome do arquivo.

struct MapEntry
{
    std::string path;           // caminho do arquivo (pasta + nome, separador '/')
    std::string name;           // nome do cabeçalho
    MapDifficulty difficulty = MapDifficulty::Unspecified;
};

// Carrega todos os arquivos *.txt de `directory`. Arquivos que não são mapas
// válidos ficam de fora e o motivo vai para `errors` (opcional). Pasta inexistente
// resulta em lista vazia com um erro.
std::vector<MapEntry> ListMaps(const std::string& directory, std::vector<std::string>* errors = nullptr);

// Índice do mapa cujo arquivo é `path` (comparação por caminho normalizado), ou -1.
int FindMap(const std::vector<MapEntry>& maps, const std::string& path);

// Índice `step` posições adiante (negativo para trás), com volta ao início.
// Se `current` for -1, +1 vai ao primeiro e -1 ao último. Lista vazia retorna -1.
int CycleMap(int count, int current, int step);

// true para o arquivo-modelo de mapas (template.txt), que fica fora do rodízio.
bool IsTemplateMap(const std::string& path);

// Ordem dos mapas de uma temporada de `races` corridas, como índices em `pool`
// (a dificuldade de cada mapa disponível). A primeira corrida é sempre num mapa
// simples e a última num difícil, quando o pool tem mapas dessas categorias
// (com uma corrida só, vale a regra da primeira); as do meio sorteiam entre
// todos. Não repete mapa enquanto houver outro disponível e evita o mesmo mapa
// em corridas seguidas. Determinístico pela seed; pool vazio dá lista vazia.
std::vector<int> PickSeasonMaps(const std::vector<MapDifficulty>& pool, int races, std::uint32_t seed);

// Pasta de um caminho de mapa ("maps/dvd.txt" -> "maps"; "dvd.txt" -> ".").
std::string MapDirectory(const std::string& path);
