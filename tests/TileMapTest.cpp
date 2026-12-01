// Testes do formato de mapa, da checagem de caminho e da malha dos tiles.
#include <cmath>
#include <cstdio>
#include <string>

#include <glm/glm.hpp>

#include "MapMesh.h"
#include "TileMap.h"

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

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

bool Contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

// Falha esperada: retorna a mensagem de erro (vazia se o parse passou indevidamente).
std::string ParseError(const std::string& text)
{
    TileMap map;
    std::string error;
    if (ParseTileMap(text, map, error)) return "";
    return error;
}

void TestParseBasic()
{
    const std::string text =
        "; comentario\n"
        "name: Teste  # comentario no cabecalho\n"
        "tile: 8\n"
        "\n"
        "---\n"
        "#S=\n"   // topo (y = 2)
        "G.\n"    // linha curta: completada com chão
        "#  #\n"  // base (y = 0); a mais longa define a largura
        "\n\n";   // linhas vazias finais ignoradas
    TileMap map;
    std::string error;
    CHECK(ParseTileMap(text, map, error));
    CHECK(error.empty());
    CHECK(map.name == "Teste");
    CHECK(Near(map.tileSize, 8.0f));
    CHECK(map.width == 4);
    CHECK(map.height == 3);

    // Primeira linha do texto é o topo
    CHECK(map.At(0, 2) == Tile::Wall);
    CHECK(map.At(1, 2) == Tile::Spawn);
    CHECK(map.At(2, 2) == Tile::Gate);
    CHECK(map.At(3, 2) == Tile::Floor); // padding
    CHECK(map.At(0, 1) == Tile::Goal);
    CHECK(map.At(1, 1) == Tile::Floor);
    CHECK(map.At(0, 0) == Tile::Wall);
    CHECK(map.At(1, 0) == Tile::Floor); // espaço = chão
    CHECK(map.At(3, 0) == Tile::Wall);

    // Fora da grade é parede
    CHECK(map.At(-1, 0) == Tile::Wall);
    CHECK(map.At(0, -1) == Tile::Wall);
    CHECK(map.At(4, 0) == Tile::Wall);
    CHECK(map.At(0, 3) == Tile::Wall);

    // Portão só é sólido fechado
    CHECK(map.IsSolid(2, 2, true));
    CHECK(!map.IsSolid(2, 2, false));
    CHECK(map.IsSolid(0, 0, false));
    CHECK(!map.IsSolid(1, 1, true));

    CHECK(map.Count(Tile::Spawn) == 1);
    CHECK(map.CellsOfType(Tile::Goal).size() == 1);
    CHECK(map.CellsOfType(Tile::Goal)[0] == glm::ivec2(0, 1));

    // Geometria do mundo
    CHECK(Near(map.WorldSize().x, 32.0f) && Near(map.WorldSize().y, 24.0f));
    Rect r = map.TileRect(1, 2);
    CHECK(Near(r.center.x, 12.0f) && Near(r.center.y, 20.0f) && Near(r.halfSize.x, 4.0f));
    CHECK(map.CellAt({12.0f, 20.0f}) == glm::ivec2(1, 2));
    CHECK(map.CellAt({-0.1f, 0.0f}) == glm::ivec2(-1, 0));
}

void TestParseDefaultsAndCRLF()
{
    TileMap map;
    std::string error;
    CHECK(ParseTileMap("---\r\nSG\r\n", map, error));
    CHECK(map.width == 2 && map.height == 1);
    CHECK(Near(map.tileSize, 16.0f));
    CHECK(map.name.empty());
}

void TestParseDuration()
{
    TileMap map;
    std::string error;
    CHECK(ParseTileMap("duration: 5-20\n---\nSG\n", map, error));
    CHECK(map.hasDuration && map.duration.min == 5.0f && map.duration.max == 20.0f);

    CHECK(ParseTileMap("---\nSG\n", map, error));
    CHECK(!map.hasDuration);

    std::string e = ParseError("name: x\nduration: rapido\n---\nSG\n");
    CHECK(Contains(e, "linha 2") && Contains(e, "MIN-MAX"));
    e = ParseError("duration: 20-5\n---\nSG\n");
    CHECK(Contains(e, "linha 1"));
}

void TestParseDifficulty()
{
    TileMap map;
    std::string error;
    CHECK(ParseTileMap("---\nSG\n", map, error));
    CHECK(map.difficulty == MapDifficulty::Unspecified);

    const struct { const char* text; MapDifficulty expected; } accepted[] = {
        {"simple", MapDifficulty::Simple}, {"simples", MapDifficulty::Simple}, {"SIMPLE", MapDifficulty::Simple},
        {"hard", MapDifficulty::Hard},     {"dificil", MapDifficulty::Hard},   {" Hard ", MapDifficulty::Hard},
    };
    for (const auto& a : accepted) {
        CHECK(ParseTileMap(std::string("difficulty: ") + a.text + "\n---\nSG\n", map, error));
        CHECK(map.difficulty == a.expected);
    }

    std::string e = ParseError("name: x\ndifficulty: media\n---\nSG\n");
    CHECK(Contains(e, "linha 2") && Contains(e, "difficulty"));
    e = ParseError("difficulty:\n---\nSG\n");
    CHECK(Contains(e, "linha 1") && Contains(e, "difficulty"));

    MapDifficulty d = MapDifficulty::Hard;
    CHECK(!ParseDifficulty("", d) && d == MapDifficulty::Hard); // falha não altera a saída
    CHECK(std::string(DifficultyName(MapDifficulty::Simple)) == "simples");
    CHECK(std::string(DifficultyName(MapDifficulty::Hard)) == "dificil");
    CHECK(std::string(DifficultyName(MapDifficulty::Unspecified)) == "sem categoria");
}

void TestParseErrors()
{
    std::string e;
    e = ParseError("SG\n");                         CHECK(Contains(e, "---"));
    e = ParseError("tile: 0\n---\nSG\n");          CHECK(Contains(e, "linha 1") && Contains(e, "tile"));
    e = ParseError("tile: -3\n---\nSG\n");         CHECK(Contains(e, "tile"));
    e = ParseError("tile: abc\n---\nSG\n");        CHECK(Contains(e, "tile"));
    e = ParseError("name: x\ncor: azul\n---\nSG\n"); CHECK(Contains(e, "linha 2") && Contains(e, "cor"));
    e = ParseError("so texto\n---\nSG\n");         CHECK(Contains(e, "linha 1"));
    e = ParseError("---\nSG\nS?G\n");              CHECK(Contains(e, "linha 3") && Contains(e, "coluna 2"));
    e = ParseError("---\n#G#\n");                  CHECK(Contains(e, "spawn"));
    e = ParseError("---\n#S#\n");                  CHECK(Contains(e, "objetivo"));
    e = ParseError("---\n\n\n");                   CHECK(Contains(e, "vazia"));

    // Em caso de erro o mapa de saída não é alterado
    TileMap map;
    map.name = "anterior";
    std::string error;
    CHECK(!ParseTileMap("---\n#S#\n", map, error));
    CHECK(map.name == "anterior");

    // Arquivo inexistente
    CHECK(!LoadTileMap("maps/nao_existe.txt", map, error));
    CHECK(Contains(error, "nao_existe"));
}

TileMap MustParse(const std::string& text)
{
    TileMap map;
    std::string error;
    if (!ParseTileMap(text, map, error)) std::fprintf(stderr, "parse falhou: %s\n", error.c_str());
    return map;
}

void TestReachable()
{
    // Corredor de 2 tiles (32) comporta rato de 24
    TileMap open = MustParse(
        "tile: 16\n---\n"
        "##########\n"
        "#SS......#\n"
        "#SS......#\n"
        "######..##\n"
        "#GG.....##\n"
        "#GG.....##\n"
        "##########\n");
    CHECK(CheckReachable(open, 24.0f).empty());

    // Parede fechando a passagem
    TileMap closed = MustParse(
        "tile: 16\n---\n"
        "##########\n"
        "#SS..#...#\n"
        "#SS..#...#\n"
        "######..##\n"
        "#GG.....##\n"
        "#GG.....##\n"
        "##########\n");
    CHECK(Contains(CheckReachable(closed, 24.0f), "caminho"));

    // Corredor de 1 tile: passa um rato de 16, não um de 24
    TileMap narrow = MustParse(
        "tile: 16\n---\n"
        "########\n"
        "#SS....#\n"
        "#SS....#\n"
        "#####.##\n"
        "#GG....#\n"
        "#GG....#\n"
        "########\n");
    CHECK(!CheckReachable(narrow, 24.0f).empty());
    CHECK(CheckReachable(narrow, 16.0f).empty());

    // Portão não bloqueia o caminho (está aberto durante a corrida)
    TileMap gated = MustParse(
        "tile: 16\n---\n"
        "#######\n"
        "#SS==GG#\n"
        "#SS==GG#\n"
        "#######\n");
    CHECK(CheckReachable(gated, 24.0f).empty());

    // Spawn pequeno demais para o rato
    TileMap tinySpawn = MustParse("tile: 16\n---\n###\n#S#\n###\n#G#\n");
    CHECK(Contains(CheckReachable(tinySpawn, 24.0f), "spawn"));

    CHECK(!CheckReachable(open, 0.0f).empty());
}

void TestShippedMaps()
{
    const char* paths[] = {"maps/dvd.txt", "maps/map1.txt", "maps/template.txt"};
    for (const char* path : paths) {
        TileMap map;
        std::string error;
        bool ok = LoadTileMap(path, map, error);
        if (!ok) std::fprintf(stderr, "%s\n", error.c_str());
        CHECK(ok);
        CHECK(!map.name.empty());
        std::string reach = CheckReachable(map, 24.0f);
        if (!reach.empty()) std::fprintf(stderr, "%s: %s\n", path, reach.c_str());
        CHECK(reach.empty());
    }
}

// Invariantes de MapMesh: um índice por canto de quad, CCW visto de +Z, e a
// área total dos quads igual à área dos tiles do tipo pedido.
void TestTileMesh()
{
    TileMap map = MustParse(
        "tile: 10\n---\n"
        "###.#\n"   // y = 2: um trecho de 3 e um de 1
        "S...G\n"   // y = 1
        "#.#.#\n"); // y = 0: três trechos isolados
    MeshData walls = BuildTileMesh(map, Tile::Wall);
    CHECK(walls.vertices.size() == 5 * 4); // 2 + 3 trechos
    CHECK(walls.indices.size() == 5 * 6);

    float area = 0.0f;
    bool ccw = true, inRange = true, normalOk = true, uvOk = true;
    for (std::size_t t = 0; t + 2 < walls.indices.size(); t += 3) {
        const Vertex& a = walls.vertices[walls.indices[t]];
        const Vertex& b = walls.vertices[walls.indices[t + 1]];
        const Vertex& c = walls.vertices[walls.indices[t + 2]];
        float cross = (b.position.x - a.position.x) * (c.position.y - a.position.y) -
                      (b.position.y - a.position.y) * (c.position.x - a.position.x);
        ccw &= cross > 0.0f;
        area += cross * 0.5f;
    }
    for (const Vertex& v : walls.vertices) {
        normalOk &= Near(v.normal.z, 1.0f) && Near(v.position.z, 0.0f);
        inRange &= v.position.x >= 0.0f && v.position.x <= 50.0f && v.position.y >= 0.0f && v.position.y <= 30.0f;
        uvOk &= v.uv.y == 0.0f || v.uv.y == 1.0f;
    }
    for (std::uint32_t i : walls.indices) inRange &= i < walls.vertices.size();
    CHECK(ccw);
    CHECK(normalOk);
    CHECK(inRange);
    CHECK(uvOk);
    CHECK(Near(area, static_cast<float>(map.Count(Tile::Wall)) * 100.0f));

    // O trecho de 3 paredes no topo vira um quad de 30 x 10 com UV até 3
    bool foundRun = false;
    for (std::size_t q = 0; q < walls.vertices.size(); q += 4) {
        const Vertex& bl = walls.vertices[q];
        const Vertex& tr = walls.vertices[q + 2];
        if (Near(bl.position.x, 0.0f) && Near(bl.position.y, 20.0f)) {
            foundRun = Near(tr.position.x, 30.0f) && Near(tr.position.y, 30.0f) && Near(tr.uv.x, 3.0f);
        }
    }
    CHECK(foundRun);

    // Tipo sem tiles: malha vazia
    MeshData gates = BuildTileMesh(map, Tile::Gate);
    CHECK(gates.vertices.empty() && gates.indices.empty());

    MeshData goal = BuildTileMesh(map, Tile::Goal);
    CHECK(goal.vertices.size() == 4);
    CHECK(Near(goal.vertices[0].position.x, 40.0f) && Near(goal.vertices[0].position.y, 10.0f));
}

void TestRegions()
{
    // Grade (a primeira linha é o topo, y = 4):
    //   y4  #######
    //   y3  #GG..G#     L em (1..2, 2..3) + (2,2); bloco isolado em (5,3)
    //   y2  #.G...#
    //   y1  #S..G.#     (4,1) só encosta na diagonal de nada; grupo próprio
    //   y0  #######
    TileMap map;
    std::string error;
    const bool ok = ParseTileMap("tile: 10\n---\n#######\n#GG..G#\n#.G...#\n#S..G.#\n#######\n", map, error);
    CHECK(ok);
    if (!ok) return;

    const std::vector<Rect> goals = map.Regions(Tile::Goal);
    CHECK(goals.size() == 3);
    if (goals.size() == 3) {
        // Ordem: célula mais baixa primeiro, depois a mais à esquerda
        CHECK(Near(goals[0].center.x, 45.0f) && Near(goals[0].center.y, 15.0f)); // (4,1)
        CHECK(Near(goals[0].halfSize.x, 5.0f) && Near(goals[0].halfSize.y, 5.0f));
        CHECK(Near(goals[1].Min().x, 10.0f) && Near(goals[1].Min().y, 20.0f));   // L: x 1..2, y 2..3
        CHECK(Near(goals[1].Max().x, 30.0f) && Near(goals[1].Max().y, 40.0f));
        CHECK(Near(goals[2].Min().x, 50.0f) && Near(goals[2].Min().y, 30.0f));   // (5,3)
        CHECK(Near(goals[2].Max().x, 60.0f) && Near(goals[2].Max().y, 40.0f));
    }

    // Diagonal não liga: dois grupos
    TileMap diagonal;
    CHECK(ParseTileMap("---\n#####\n#SG.#\n#..G#\n#####\n", diagonal, error));
    CHECK(diagonal.Regions(Tile::Goal).size() == 2);

    // Paredes cobrem a borda inteira: um grupo só, do tamanho do mundo
    const std::vector<Rect> walls = map.Regions(Tile::Wall);
    CHECK(walls.size() == 1);
    if (!walls.empty()) {
        CHECK(Near(walls[0].Min().x, 0.0f) && Near(walls[0].Min().y, 0.0f));
        CHECK(Near(walls[0].Max().x, map.WorldSize().x) && Near(walls[0].Max().y, map.WorldSize().y));
    }
    CHECK(map.Regions(Tile::Gate).empty());
    CHECK(TileMap{}.Regions(Tile::Goal).empty());

    // Posicionamento do queijo: quadrado centrado, limitado pelo menor lado e
    // pelo tamanho nativo do sprite
    const Rect strip{{50.0f, 20.0f}, {16.0f, 48.0f}}; // 2x6 tiles de 16
    Rect square = CenteredSquare(strip, 48.0f);
    CHECK(Near(square.center.x, 50.0f) && Near(square.center.y, 20.0f));
    CHECK(Near(square.halfSize.x, 16.0f) && Near(square.halfSize.y, 16.0f));
    square = CenteredSquare(Rect{{0.0f, 0.0f}, {32.0f, 32.0f}}, 48.0f); // 4x4 tiles
    CHECK(Near(square.halfSize.x, 24.0f) && Near(square.halfSize.y, 24.0f));
    square = CenteredSquare(Rect{{0.0f, 0.0f}, {24.0f, 24.0f}}, 48.0f); // 3x3 tiles
    CHECK(Near(square.halfSize.x, 24.0f) && Near(square.halfSize.y, 24.0f));

    // Sprite de rato: hitbox de 24 dentro de 32 pixels, para qualquer tamanho
    const Rect body{{100.0f, 60.0f}, {15.0f, 15.0f}}; // rato de tamanho 1.25
    const Rect sprite = Scaled(body, 32.0f / 24.0f);
    CHECK(Near(sprite.center.x, 100.0f) && Near(sprite.center.y, 60.0f));
    CHECK(Near(sprite.halfSize.x, 20.0f) && Near(sprite.halfSize.y, 20.0f));

    // Mapas do jogo: um objetivo cada, cobrindo exatamente os seus tiles G
    for (const char* path : {"maps/map1.txt", "maps/dvd.txt"}) {
        TileMap shipped;
        CHECK(LoadTileMap(path, shipped, error));
        const std::vector<Rect> regions = shipped.Regions(Tile::Goal);
        CHECK(regions.size() == 1);
        if (regions.size() == 1) {
            const Rect& r = regions[0];
            const float area = (r.halfSize.x * 2.0f) * (r.halfSize.y * 2.0f);
            CHECK(Near(area, static_cast<float>(shipped.Count(Tile::Goal)) * shipped.tileSize * shipped.tileSize));
        }
    }
}

} // namespace

// Blocos extrudados: topo mesclado em z = h, laterais só nas arestas expostas
// (inclusive na borda da grade), todas CCW vistas de fora.
void TestTileBlocks()
{
    // y = 1: "##G"   y = 0: "#S."  -> paredes em (0,1), (1,1), (0,0)
    TileMap map = MustParse("tile: 10\n---\n##G\n#S.\n");
    const float h = 12.5f;
    MeshData blocks = BuildTileBlocks(map, Tile::Wall, h);
    // 2 quads de topo (um trecho por linha) + 8 laterais expostas
    CHECK(blocks.vertices.size() == 10 * 4);
    CHECK(blocks.indices.size() == 10 * 6);

    bool facesOk = true, zOk = true, indexOk = true;
    glm::vec3 vectorArea(0.0f); // soma de área * normal: sem o fundo, sobra só o topo
    float topArea = 0.0f, sideArea = 0.0f;
    for (std::uint32_t i : blocks.indices) indexOk &= i < blocks.vertices.size();
    for (std::size_t t = 0; indexOk && t + 2 < blocks.indices.size(); t += 3) {
        const Vertex& a = blocks.vertices[blocks.indices[t]];
        const Vertex& b = blocks.vertices[blocks.indices[t + 1]];
        const Vertex& c = blocks.vertices[blocks.indices[t + 2]];
        const glm::vec3 cross = glm::cross(b.position - a.position, c.position - a.position);
        const float area = glm::length(cross) * 0.5f;
        facesOk &= area > 0.0f && glm::dot(glm::normalize(cross), a.normal) > 0.9999f;
        facesOk &= a.normal == b.normal && b.normal == c.normal;
        vectorArea += cross * 0.5f;
        if (a.normal.z > 0.5f) topArea += area;
        else sideArea += area;
    }
    for (const Vertex& v : blocks.vertices) zOk &= Near(v.position.z, 0.0f) || Near(v.position.z, h);
    CHECK(indexOk);
    CHECK(facesOk);
    CHECK(zOk);
    CHECK(Near(topArea, 300.0f, 1e-2f));
    CHECK(Near(sideArea, 8.0f * 10.0f * h, 1e-2f));
    CHECK(Near(vectorArea.x, 0.0f, 1e-2f) && Near(vectorArea.y, 0.0f, 1e-2f) && Near(vectorArea.z, 300.0f, 1e-2f));

    // Faces na borda da grade (oeste em x = 0, norte em y = 20) e nenhuma entre as duas paredes de cima
    bool westBorder = false, northBorder = false, hiddenFace = false;
    for (std::size_t q = 0; q < blocks.vertices.size(); q += 4) {
        const Vertex& v = blocks.vertices[q];
        bool allX0 = true, allY20 = true, allX10Top = true;
        for (std::size_t k = q; k < q + 4; ++k) {
            const glm::vec3& p = blocks.vertices[k].position;
            allX0 &= Near(p.x, 0.0f);
            allY20 &= Near(p.y, 20.0f);
            allX10Top &= Near(p.x, 10.0f) && p.y >= 10.0f - 1e-4f;
        }
        westBorder |= allX0 && v.normal.x < -0.5f;
        northBorder |= allY20 && v.normal.y > 0.5f;
        hiddenFace |= allX10Top && v.normal.z == 0.0f;
    }
    CHECK(westBorder);
    CHECK(northBorder);
    CHECK(!hiddenFace);

    // UV lateral: vertical vai até h / tile
    bool sideUv = false;
    for (const Vertex& v : blocks.vertices)
        if (v.normal.z == 0.0f && Near(v.uv.y, h / 10.0f)) sideUv = true;
    CHECK(sideUv);

    // Tipo ausente e alturas inválidas: vazio
    CHECK(BuildTileBlocks(map, Tile::Gate, h).vertices.empty());
    CHECK(BuildTileBlocks(map, Tile::Wall, 0.0f).vertices.empty());
    CHECK(BuildTileBlocks(map, Tile::Wall, -1.0f).indices.empty());
    CHECK(BuildTileBlocks(map, Tile::Wall, std::nanf("")).vertices.empty());
    CHECK(BuildTileBlocks(map, Tile::Wall, INFINITY).vertices.empty());
}

void TestGoalDistances()
{
    // y3 #####
    // y2 #G.##
    // y1 #.=.#    portão em (2,1) é atravessável
    // y0 ####S    (4,0) isolado
    TileMap map = MustParse("tile: 10\n---\n#####\n#G.##\n#.=.#\n####S\n");
    const std::vector<int> d = GoalDistances(map);
    CHECK(d.size() == 20);
    if (d.size() != 20) return;
    auto at = [&](int x, int y) { return d[static_cast<std::size_t>(y * 5 + x)]; };
    CHECK(at(1, 2) == 0);
    CHECK(at(2, 2) == 1);
    CHECK(at(1, 1) == 1);
    CHECK(at(2, 1) == 2);
    CHECK(at(3, 1) == 3);
    CHECK(at(4, 0) == -1); // chão sem caminho
    CHECK(at(0, 0) == -1); // parede
    CHECK(at(3, 2) == -1);

    // Sem objetivo: tudo inalcançável
    TileMap noGoal;
    noGoal.width = 4;
    noGoal.height = 1;
    noGoal.tiles = {Tile::Wall, Tile::Spawn, Tile::Floor, Tile::Wall};
    bool allUnreachable = true;
    for (int v : GoalDistances(noGoal)) allUnreachable &= v == -1;
    CHECK(allUnreachable);
    CHECK(GoalDistances(noGoal).size() == 4);
}

int main()
{
    TestRegions();
    TestParseBasic();
    TestParseDefaultsAndCRLF();
    TestParseErrors();
    TestParseDuration();
    TestParseDifficulty();
    TestReachable();
    TestShippedMaps();
    TestTileMesh();
    TestTileBlocks();
    TestGoalDistances();

    std::printf("TileMapTest: %d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
