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
    src/SeedFinder.cpp src/Betting.cpp src/RacePlanner.cpp src/Game.cpp src/Ui.cpp src/MapCatalog.cpp)

add_executable(rats ${RATS_SOURCES})
target_link_libraries(rats PRIVATE rats_options glad glfw)

# O jogo carrega shaders/ e maps/ relativos ao diretório de trabalho:
# copia os dois para junto do executável e aponta o depurador do VS para a raiz.
add_custom_command(TARGET rats POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:rats>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/maps    $<TARGET_FILE_DIR:rats>/maps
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

    function(rats_add_test name)
        add_executable(${name} tests/${name}.cpp ${ARGN})
        target_link_libraries(${name} PRIVATE rats_options)
        add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endfunction()

    rats_add_test(PrimitivesTest  src/Primitives.cpp)
    rats_add_test(RaceTest        src/Race.cpp src/TileMap.cpp)
    rats_add_test(TileMapTest     src/TileMap.cpp src/MapMesh.cpp)
    rats_add_test(HudTextTest     src/HudText.cpp)
    rats_add_test(SeedFinderTest  src/SeedFinder.cpp src/Race.cpp src/TileMap.cpp)
    rats_add_test(BettingTest     src/Betting.cpp)
    rats_add_test(RacePlannerTest ${PLAN_SRC})
    rats_add_test(GameTest        src/Game.cpp ${PLAN_SRC})
    rats_add_test(UiTest          src/Ui.cpp src/HudText.cpp src/Game.cpp ${PLAN_SRC})
    rats_add_test(MapCatalogTest  src/MapCatalog.cpp src/TileMap.cpp)
    rats_add_test(MapsTest        src/MapCatalog.cpp ${PLAN_SRC})
endif()
