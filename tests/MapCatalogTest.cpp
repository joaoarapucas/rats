// Testes do catálogo de mapas usado pelo modo debug.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "MapCatalog.h"
#include "TestCheck.h"

namespace fs = std::filesystem;

namespace {

void WriteFile(const fs::path& path, const std::string& text)
{
    std::ofstream file(path, std::ios::binary);
    file << text;
}

std::string Map(const char* name, const char* difficulty)
{
    std::string header = std::string("name: ") + name + "\n";
    if (difficulty) header += std::string("difficulty: ") + difficulty + "\n";
    return header + "---\n####\n#SG#\n####\n";
}

// Pasta temporária própria, apagada no destrutor.
struct TempDir
{
    fs::path path;

    TempDir()
    {
        std::random_device rd;
        path = fs::temp_directory_path() / ("rats_mapcatalog_" + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void TestListAndOrder()
{
    TempDir dir;
    WriteFile(dir.path / "b_dificil.txt", Map("B", "hard"));
    WriteFile(dir.path / "a_dificil.txt", Map("A", "dificil"));
    WriteFile(dir.path / "z_simples.txt", Map("Z", "simple"));
    WriteFile(dir.path / "m_simples.txt", Map("M", "simples"));
    WriteFile(dir.path / "c_sem.txt", Map("C", nullptr));
    WriteFile(dir.path / "quebrado.txt", "isto nao e um mapa\n");
    WriteFile(dir.path / "notas.md", Map("Ignorado", "simple")); // extensão diferente
    fs::create_directories(dir.path / "sub.txt");                 // pasta com nome de mapa

    const std::string root = dir.path.generic_string();
    std::vector<std::string> errors;
    std::vector<MapEntry> maps = ListMaps(root, &errors);

    CHECK(maps.size() == 5);
    CHECK(errors.size() == 1);
    if (errors.size() == 1) CHECK(errors[0].find("quebrado.txt") != std::string::npos);

    // Simples, difíceis, sem categoria; dentro do grupo, pelo nome do arquivo
    const char* expectedNames[] = {"M", "Z", "A", "B", "C"};
    const MapDifficulty expectedDifficulty[] = {MapDifficulty::Simple, MapDifficulty::Simple, MapDifficulty::Hard,
                                                MapDifficulty::Hard, MapDifficulty::Unspecified};
    for (std::size_t i = 0; i < maps.size() && i < 5; ++i) {
        CHECK(maps[i].name == expectedNames[i]);
        CHECK(maps[i].difficulty == expectedDifficulty[i]);
    }
    if (!maps.empty()) CHECK(maps[0].path == root + "/m_simples.txt");

    // Mesmo arquivo escrito de formas diferentes
    CHECK(FindMap(maps, root + "/a_dificil.txt") == 2);
    CHECK(FindMap(maps, root + "/./sub.txt/../a_dificil.txt") == 2);
    CHECK(FindMap(maps, fs::absolute(dir.path / "c_sem.txt").string()) == 4);
    CHECK(FindMap(maps, root + "/quebrado.txt") == -1);
    CHECK(FindMap(maps, root + "/nao_existe.txt") == -1);
    CHECK(FindMap({}, root + "/a_dificil.txt") == -1);

    // Errors é opcional
    CHECK(ListMaps(root).size() == 5);
}

void TestMissingDirectory()
{
    std::vector<std::string> errors;
    std::vector<MapEntry> maps = ListMaps("pasta/que/nao/existe", &errors);
    CHECK(maps.empty());
    CHECK(errors.size() == 1);
}

void TestCycle()
{
    CHECK(CycleMap(0, 0, 1) == -1);
    CHECK(CycleMap(0, -1, -1) == -1);
    CHECK(CycleMap(3, 0, 1) == 1);
    CHECK(CycleMap(3, 2, 1) == 0);   // volta ao início
    CHECK(CycleMap(3, 0, -1) == 2);  // volta ao fim
    CHECK(CycleMap(3, 1, -1) == 0);
    CHECK(CycleMap(3, 1, 7) == 2);
    CHECK(CycleMap(3, 1, -7) == 0);
    CHECK(CycleMap(3, -1, 1) == 0);  // fora do catálogo: +1 vai ao primeiro
    CHECK(CycleMap(3, -1, -1) == 2); // e -1 ao último
    CHECK(CycleMap(3, 5, 1) == 0);
    CHECK(CycleMap(1, 0, 1) == 0);
}

void TestMapDirectory()
{
    CHECK(MapDirectory("maps/dvd.txt") == "maps");
    CHECK(MapDirectory("dvd.txt") == ".");
    CHECK(MapDirectory("a/b/c.txt") == "a/b");
}

void TestTemplateMap()
{
    CHECK(IsTemplateMap("maps/template.txt"));
    CHECK(IsTemplateMap("template.txt"));
    CHECK(!IsTemplateMap("maps/dvd.txt"));
    CHECK(!IsTemplateMap("maps/template.txt.bak"));
}

bool Is(const std::vector<MapDifficulty>& pool, int index, MapDifficulty d)
{
    return index >= 0 && index < static_cast<int>(pool.size()) && pool[static_cast<std::size_t>(index)] == d;
}

void TestSeasonMaps()
{
    using D = MapDifficulty;
    const std::vector<D> pool = {D::Simple, D::Simple, D::Simple, D::Hard, D::Hard, D::Hard, D::Unspecified};

    // Regra principal: primeira simples, última difícil, sem repetir
    bool middleVaries = false;
    int firstMiddle = -1;
    for (std::uint32_t seed = 0; seed < 300; ++seed) {
        for (int races : {2, 3, 5, 7}) {
            auto order = PickSeasonMaps(pool, races, seed);
            CHECK(static_cast<int>(order.size()) == races);
            CHECK(Is(pool, order.front(), D::Simple));
            CHECK(Is(pool, order.back(), D::Hard));
            std::vector<int> sorted = order;
            std::sort(sorted.begin(), sorted.end());
            CHECK(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());
        }
        auto three = PickSeasonMaps(pool, 3, seed);
        if (firstMiddle < 0) firstMiddle = three[1];
        middleVaries |= three[1] != firstMiddle;
    }
    CHECK(middleVaries);
    CHECK(PickSeasonMaps(pool, 3, 42u) == PickSeasonMaps(pool, 3, 42u));

    // Mais corridas que mapas: repete, mas nunca o mesmo mapa em corridas seguidas
    const std::vector<D> small = {D::Simple, D::Hard, D::Simple};
    for (std::uint32_t seed = 0; seed < 100; ++seed) {
        auto order = PickSeasonMaps(small, 8, seed);
        CHECK(order.size() == 8);
        CHECK(Is(small, order.front(), D::Simple) && Is(small, order.back(), D::Hard));
        for (std::size_t i = 1; i < order.size(); ++i) CHECK(order[i] != order[i - 1]);
        for (int idx : order) CHECK(idx >= 0 && idx < 3);
    }

    // Uma corrida: vale a regra da primeira
    for (std::uint32_t seed = 0; seed < 20; ++seed) {
        auto one = PickSeasonMaps(pool, 1, seed);
        CHECK(one.size() == 1 && Is(pool, one[0], D::Simple));
    }

    // Categoria ausente: usa qualquer mapa
    const std::vector<D> onlyHard = {D::Hard, D::Hard};
    auto h = PickSeasonMaps(onlyHard, 3, 1u);
    CHECK(h.size() == 3 && h[0] >= 0 && h[1] >= 0 && h[2] >= 0);
    CHECK(h[0] != h[2]); // com 2 mapas e 3 corridas o do meio repete um vizinho
    const std::vector<D> onlySimple = {D::Simple};
    auto s1 = PickSeasonMaps(onlySimple, 3, 1u);
    CHECK(s1 == std::vector<int>({0, 0, 0})); // um mapa só: repete
    CHECK(PickSeasonMaps({}, 3, 1u).empty());
    CHECK(PickSeasonMaps(pool, 0, 1u).empty());
}

} // namespace

int main()
{
    TestListAndOrder();
    TestMissingDirectory();
    TestCycle();
    TestMapDirectory();
    TestTemplateMap();
    TestSeasonMaps();
    return TestSummary("MapCatalogTest");
}
