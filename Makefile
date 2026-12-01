CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread
CPPFLAGS += -Iinclude -isystem include/glm -Isrc

ifeq ($(OS),Windows_NT)
# Windows: usa o g++ do MSYS2 (UCRT64) mesmo rodando no cmd/PowerShell, sem
# precisar dele no PATH. Outra instalação: make MSYS2=D:/msys64
MSYS2    ?= C:/msys64
ifneq ($(wildcard $(MSYS2)/ucrt64/bin/g++.exe),)
SHELL    := $(MSYS2)/usr/bin/sh.exe
export PATH := $(MSYS2)/ucrt64/bin;$(MSYS2)/usr/bin;$(PATH)
endif
ifeq ($(origin CC),default)
CC       := gcc
endif
EXE      := .exe
# Estático: os .exe rodam em qualquer Windows, sem DLLs do MSYS2 (glfw3,
# libstdc++, libgcc, winpthread) ao lado ou no PATH
LDFLAGS  += -static
LDLIBS   += -lglfw3 -lopengl32 -lgdi32
else
EXE      :=
LDLIBS   += $(shell pkg-config --libs glfw3 2>/dev/null || echo -lglfw) -ldl
endif

LINK      = $(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp %.o,$^) $(LDFLAGS) -o $@

APP_SRC  := src/main.cpp src/Window.cpp src/Shader.cpp src/Mesh.cpp src/Primitives.cpp \
            src/Camera.cpp src/Race.cpp src/TileMap.cpp src/MapMesh.cpp src/HudText.cpp src/SeedFinder.cpp \
            src/Betting.cpp src/RacePlanner.cpp src/Game.cpp src/Ui.cpp src/MapCatalog.cpp \
            src/Roster.cpp src/Interventions.cpp src/Season.cpp \
            src/Gif.cpp src/Texture.cpp src/Sprites.cpp \
            src/CameraRig.cpp src/Confetti.cpp src/ConfettiRenderer.cpp src/WorldRenderer.cpp             src/Font.cpp src/StbTrueType.cpp src/PngWriter.cpp src/Jackpot.cpp src/ScreenDirector.cpp             src/UiRenderer.cpp src/PostFx.cpp
TOOLS    := tools/rats_balance$(EXE) tools/rats_mapstats$(EXE)
TESTS    := tests/PrimitivesTest tests/RaceTest tests/TileMapTest tests/HudTextTest tests/SeedFinderTest \
            tests/BettingTest tests/RacePlannerTest tests/GameTest tests/UiTest tests/MapCatalogTest tests/MapsTest \
            tests/RosterTest tests/InterventionsTest tests/SeasonTest tests/GifTest tests/CameraRigTest \
            tests/ConfettiTest tests/FontTest tests/JackpotTest tests/ScreenDirectorTest
TEST_BINS := $(addsuffix $(EXE),$(TESTS))

PLAN_SRC := src/RacePlanner.cpp src/Betting.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp
PLAN_HDR := src/RacePlanner.h src/Betting.h src/SeedFinder.h src/Race.h src/TileMap.h src/Geometry.h
SEASON_SRC := src/Roster.cpp src/Interventions.cpp src/Season.cpp
SEASON_HDR := src/Roster.h src/Interventions.h src/Season.h

.PHONY: all test tools clean run

all: rats$(EXE)

ifneq ($(EXE),)
.PHONY: rats
rats: rats$(EXE)
endif

src/glad.o: src/glad.c
	$(CC) -O2 -Iinclude -c $< -o $@

rats$(EXE): $(filter %.cpp,$(APP_SRC)) src/glad.o src/*.h
	$(LINK) $(LDLIBS)

test: $(TEST_BINS)
	@for t in $(TEST_BINS); do ./$$t || exit 1; done

tools: $(TOOLS)

run: rats$(EXE)
	./rats$(EXE)

clean:
	rm -f rats$(EXE) src/glad.o $(TEST_BINS) $(TOOLS)

tests/PrimitivesTest$(EXE): tests/PrimitivesTest.cpp src/Primitives.cpp src/Primitives.h src/Vertex.h
	$(LINK)

tests/RaceTest$(EXE): tests/RaceTest.cpp src/Race.cpp src/TileMap.cpp src/Race.h src/TileMap.h src/Geometry.h
	$(LINK)

tests/TileMapTest$(EXE): tests/TileMapTest.cpp src/TileMap.cpp src/MapMesh.cpp src/TileMap.h src/MapMesh.h src/Geometry.h src/Vertex.h
	$(LINK)

tests/HudTextTest$(EXE): tests/HudTextTest.cpp src/HudText.cpp src/HudText.h
	$(LINK)

FONT_SRC := src/Font.cpp src/StbTrueType.cpp
FONT_HDR := src/Font.h src/Theme.h include/stb/stb_truetype.h

tests/FontTest$(EXE): tests/FontTest.cpp $(FONT_SRC) src/PngWriter.cpp $(FONT_HDR) src/PngWriter.h
	$(LINK)

tests/JackpotTest$(EXE): tests/JackpotTest.cpp src/Jackpot.cpp src/Jackpot.h
	$(LINK)

tests/ScreenDirectorTest$(EXE): tests/ScreenDirectorTest.cpp src/ScreenDirector.cpp src/ScreenDirector.h src/Game.h
	$(LINK)

tests/SeedFinderTest$(EXE): tests/SeedFinderTest.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp src/SeedFinder.h src/Race.h src/TileMap.h src/Geometry.h
	$(LINK)

tests/BettingTest$(EXE): tests/BettingTest.cpp src/Betting.cpp src/Betting.h
	$(LINK)

tests/RacePlannerTest$(EXE): tests/RacePlannerTest.cpp $(PLAN_SRC) $(PLAN_HDR)
	$(LINK)

tests/GameTest$(EXE): tests/GameTest.cpp src/Game.cpp src/MapCatalog.cpp $(PLAN_SRC) $(SEASON_SRC) src/Game.h $(PLAN_HDR) $(SEASON_HDR)
	$(LINK)

tests/UiTest$(EXE): tests/UiTest.cpp src/Ui.cpp src/HudText.cpp $(FONT_SRC) src/Jackpot.cpp src/CameraRig.cpp src/Primitives.cpp src/Game.cpp src/MapCatalog.cpp $(PLAN_SRC) $(SEASON_SRC) src/Ui.h src/HudText.h $(FONT_HDR) src/Jackpot.h src/CameraRig.h src/Game.h $(PLAN_HDR) $(SEASON_HDR)
	$(LINK)

tests/MapCatalogTest$(EXE): tests/MapCatalogTest.cpp src/MapCatalog.cpp src/TileMap.cpp src/MapCatalog.h src/TileMap.h src/Geometry.h
	$(LINK)

tests/MapsTest$(EXE): tests/MapsTest.cpp src/MapCatalog.cpp $(PLAN_SRC) $(SEASON_SRC) src/MapCatalog.h $(PLAN_HDR) $(SEASON_HDR)
	$(LINK)

tests/RosterTest$(EXE): tests/RosterTest.cpp src/Roster.cpp src/Race.cpp src/TileMap.cpp src/Roster.h src/Race.h src/TileMap.h
	$(LINK)

tests/InterventionsTest$(EXE): tests/InterventionsTest.cpp src/Interventions.cpp src/Roster.cpp src/Race.cpp src/TileMap.cpp $(SEASON_HDR) src/Race.h src/TileMap.h
	$(LINK)

tests/SeasonTest$(EXE): tests/SeasonTest.cpp src/Season.cpp src/Betting.cpp src/Roster.cpp src/Race.cpp src/TileMap.cpp $(SEASON_HDR) src/Betting.h src/Race.h
	$(LINK)

tests/GifTest$(EXE): tests/GifTest.cpp src/Gif.cpp src/Race.cpp src/TileMap.cpp src/Gif.h src/Race.h src/TileMap.h src/Geometry.h
	$(LINK)

tests/CameraRigTest$(EXE): tests/CameraRigTest.cpp src/CameraRig.cpp src/Primitives.cpp src/CameraRig.h src/Primitives.h src/Vertex.h
	$(LINK)

tests/ConfettiTest$(EXE): tests/ConfettiTest.cpp src/Confetti.cpp src/Confetti.h src/Theme.h
	$(LINK)

tools/rats_balance$(EXE): tools/Balance.cpp $(PLAN_SRC) $(SEASON_SRC) $(PLAN_HDR) $(SEASON_HDR)
	$(LINK)

tools/rats_mapstats$(EXE): tools/MapStats.cpp src/MapCatalog.cpp src/Race.cpp src/TileMap.cpp src/Roster.cpp src/MapCatalog.h src/Race.h src/TileMap.h src/Roster.h
	$(LINK)
