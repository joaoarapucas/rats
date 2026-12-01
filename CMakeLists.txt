cmake_minimum_required(VERSION 3.20)
project(rats LANGUAGES C CXX)

# Build multiplataforma (Windows/MSVC, Linux, macOS). O Makefile continua
# disponível para quem prefere g++/make no Linux.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de build" FORCE)
endif()

# ---------------------------------------------------------------------------
# Dependências
# ---------------------------------------------------------------------------
find_package(Threads REQUIRED)

# GLFW: usa a instalação do sistema quando existir; caso contrário, baixa e
# compila a versão fixada abaixo (caminho padrão no Windows).
option(RATS_USE_SYSTEM_GLFW "Procurar o GLFW instalado no sistema antes de baixar" ON)
if(RATS_USE_SYSTEM_GLFW)
    find_package(glfw3 3.3 CONFIG QUIET)
endif()
if(NOT TARGET glfw)
    include(FetchContent)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        URL      https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
        URL_HASH SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(glfw)
endif()

# ---------------------------------------------------------------------------
# Opções de compilação comuns
# ---------------------------------------------------------------------------
add_library(rats_options INTERFACE)
target_include_directories(rats_options INTERFACE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src)
target_include_directories(rats_options SYSTEM INTERFACE ${CMAKE_SOURCE_DIR}/include/glm)
target_link_libraries(rats_options INTERFACE Threads::Threads)
if(MINGW)
    # Executáveis sem DLLs do MinGW (libstdc++, libgcc, winpthread)
    target_link_options(rats_options INTERFACE -static)
endif()
if(MSVC)
    target_compile_options(rats_options INTERFACE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(rats_options INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(rats_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

# Loader OpenGL (C)
add_library(glad STATIC src/glad.c)
target_include_directories(glad PUBLIC ${CMAKE_SOURCE_DIR}/include)
if(NOT WIN32)
    target_link_libraries(glad PUBLIC ${CMAKE_DL_LIBS})
endif()

# ---------------------------------------------------------------------------
# Jogo
# ---------------------------------------------------------------------------
set(RATS_SOURCES
    src/main.cpp src/Window.cpp src/Shader.cpp src/Mesh.cpp src/Primitives.cpp
    src/Camera.cpp src/Race.cpp src/TileMap.cpp src/MapMesh.cpp src/HudText.cpp
    src/SeedFinder.cpp src/Betting.cpp src/RacePlanner.cpp src/Game.cpp src/Ui.cpp src/MapCatalog.cpp
    src/Roster.cpp src/Interventions.cpp src/Season.cpp
    src/Gif.cpp src/Texture.cpp src/Sprites.cpp
    src/CameraRig.cpp src/Confetti.cpp src/ConfettiRenderer.cpp src/WorldRenderer.cpp
    src/Font.cpp src/StbTrueType.cpp src/PngWriter.cpp src/Jackpot.cpp src/ScreenDirector.cpp
    src/UiRenderer.cpp src/PostFx.cpp)

add_executable(rats ${RATS_SOURCES})
# MinGW com o GLFW do sistema: prefere a biblioteca estática, para o .exe não
# depender de glfw3.dll (junto com o -static de rats_options)
if(MINGW AND glfw3_FOUND)
    find_library(RATS_GLFW_STATIC NAMES libglfw3.a)
endif()
if(RATS_GLFW_STATIC)
    target_link_libraries(rats PRIVATE rats_options glad ${RATS_GLFW_STATIC} opengl32 gdi32)
else()
    target_link_libraries(rats PRIVATE rats_options glad glfw)
endif()

# O jogo carrega shaders/, maps/ e assets/ (sprites e fontes) relativos ao
# diretório de trabalho: copia os três para junto do executável e aponta o
# depurador do VS para a raiz.
add_custom_command(TARGET rats POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:rats>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/maps    $<TARGET_FILE_DIR:rats>/maps
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets  $<TARGET_FILE_DIR:rats>/assets
    VERBATIM)
set_target_properties(rats PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT rats)

# ---------------------------------------------------------------------------
# Testes (ctest)
# ---------------------------------------------------------------------------
option(RATS_BUILD_TESTS "Compilar os testes" ON)
if(RATS_BUILD_TESTS)
    enable_testing()

    set(PLAN_SRC src/RacePlanner.cpp src/Betting.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp)
    set(SEASON_SRC src/Roster.cpp src/Interventions.cpp src/Season.cpp)

    function(rats_add_test name)
        add_executable(${name} tests/${name}.cpp ${ARGN})
        target_link_libraries(${name} PRIVATE rats_options)
        add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endfunction()

    rats_add_test(PrimitivesTest  src/Primitives.cpp)
    rats_add_test(RaceTest        src/Race.cpp src/TileMap.cpp)
    rats_add_test(TileMapTest     src/TileMap.cpp src/MapMesh.cpp)
    rats_add_test(HudTextTest     src/HudText.cpp)
    rats_add_test(FontTest        src/Font.cpp src/StbTrueType.cpp src/PngWriter.cpp)
    rats_add_test(JackpotTest     src/Jackpot.cpp)
    rats_add_test(ScreenDirectorTest src/ScreenDirector.cpp)
    rats_add_test(SeedFinderTest  src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(BettingTest     src/Betting.cpp)
    rats_add_test(RacePlannerTest ${PLAN_SRC})
    rats_add_test(GameTest        src/Game.cpp src/MapCatalog.cpp ${PLAN_SRC} ${SEASON_SRC})
    rats_add_test(UiTest          src/Ui.cpp src/HudText.cpp src/Font.cpp src/StbTrueType.cpp src/Jackpot.cpp
                                  src/CameraRig.cpp src/Primitives.cpp src/Game.cpp src/MapCatalog.cpp
                                  ${PLAN_SRC} ${SEASON_SRC})
    rats_add_test(MapCatalogTest  src/MapCatalog.cpp src/TileMap.cpp)
    rats_add_test(MapsTest        src/MapCatalog.cpp ${PLAN_SRC} ${SEASON_SRC})
    rats_add_test(RosterTest      src/Roster.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(InterventionsTest src/Interventions.cpp src/Roster.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(GifTest         src/Gif.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(SeasonTest      src/Season.cpp src/Betting.cpp src/Roster.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(CameraRigTest   src/CameraRig.cpp src/Primitives.cpp)
    rats_add_test(ConfettiTest    src/Confetti.cpp)
endif()

# Ferramenta de balanceamento dos bastidores (sem OpenGL)
add_executable(rats_balance tools/Balance.cpp
    src/RacePlanner.cpp src/Betting.cpp src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp
    src/Roster.cpp src/Interventions.cpp src/Season.cpp)
target_link_libraries(rats_balance PRIVATE rats_options)

# Estatísticas de imprevisibilidade dos mapas (sem OpenGL)
add_executable(rats_mapstats tools/MapStats.cpp
    src/MapCatalog.cpp src/Race.cpp src/TileMap.cpp src/Roster.cpp)
target_link_libraries(rats_mapstats PRIVATE rats_options)
