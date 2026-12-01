CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread
CPPFLAGS += -Iinclude -isystem include/glm -Isrc
LDLIBS   += $(shell pkg-config --libs glfw3 2>/dev/null || echo -lglfw) -ldl

APP_SRC  := src/main.cpp src/Window.cpp src/Shader.cpp src/Mesh.cpp src/Primitives.cpp \
            src/Camera.cpp src/Race.cpp src/TileMap.cpp src/MapMesh.cpp src/HudText.cpp src/SeedFinder.cpp \
            src/Betting.cpp src/RacePlanner.cpp src/Game.cpp src/Ui.cpp src/MapCatalog.cpp
TESTS    := tests/PrimitivesTest tests/RaceTest tests/TileMapTest tests/HudTextTest tests/SeedFinderTest \
            tests/BettingTest tests/RacePlannerTest tests/GameTest tests/UiTest tests/MapCatalogTest tests/MapsTest

.PHONY: all test clean run

all: rats

src/glad.o: src/glad.c
	$(CC) -O2 -Iinclude -c $< -o $@

rats: $(filter %.cpp,$(APP_SRC)) src/glad.o src/*.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@ $(LDLIBS)

tests/PrimitivesTest: tests/PrimitivesTest.cpp src/Primitives.cpp src/Primitives.h src/Vertex.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/RaceTest: tests/RaceTest.cpp src/Race.cpp src/TileMap.cpp src/Race.h src/TileMap.h src/Geometry.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/TileMapTest: tests/TileMapTest.cpp src/TileMap.cpp src/MapMesh.cpp src/TileMap.h src/MapMesh.h src/Geometry.h src/Vertex.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

run: rats
	./rats

clean:
	rm -f rats src/glad.o $(TESTS)

tests/HudTextTest: tests/HudTextTest.cpp src/HudText.cpp src/HudText.h src/Geometry.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/SeedFinderTest: tests/SeedFinderTest.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp src/SeedFinder.h src/Race.h src/TileMap.h src/Geometry.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/BettingTest: tests/BettingTest.cpp src/Betting.cpp src/Betting.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

PLAN_SRC := src/RacePlanner.cpp src/Betting.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp
PLAN_HDR := src/RacePlanner.h src/Betting.h src/SeedFinder.h src/Race.h src/TileMap.h src/Geometry.h

tests/RacePlannerTest: tests/RacePlannerTest.cpp $(PLAN_SRC) $(PLAN_HDR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/GameTest: tests/GameTest.cpp src/Game.cpp $(PLAN_SRC) src/Game.h $(PLAN_HDR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/UiTest: tests/UiTest.cpp src/Ui.cpp src/HudText.cpp src/Game.cpp $(PLAN_SRC) src/Ui.h src/HudText.h src/Game.h $(PLAN_HDR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/MapCatalogTest: tests/MapCatalogTest.cpp src/MapCatalog.cpp src/TileMap.cpp src/MapCatalog.h src/TileMap.h src/Geometry.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

tests/MapsTest: tests/MapsTest.cpp src/MapCatalog.cpp $(PLAN_SRC) src/MapCatalog.h $(PLAN_HDR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) -o $@
