#pragma once

#include "TileMap.h"
#include "Vertex.h"

// Gera a geometria (sem OpenGL) de todos os tiles de um tipo num único MeshData,
// para ser desenhada com uma draw call.
//
// Os quads ficam no plano XY (z = 0), com normal +Z e ordem anti-horária vista
// de +Z. Tiles vizinhos na mesma linha são mesclados num só quad; a UV vai de 0
// a N no eixo da linha (N = tiles mesclados) e de 0 a 1 no outro, de modo que
// uma textura com GL_REPEAT se repete uma vez por tile.
MeshData BuildTileMesh(const TileMap& map, Tile type);

// Versão extrudada (modo 3D): cada tile `type` vira um bloco de z = 0 a z = `height`.
// O topo usa os mesmos trechos mesclados de BuildTileMesh (em z = height, normal +Z).
// Faces laterais só onde o vizinho não é do mesmo tipo; fora da grade conta como
// aberto, para a borda externa do mapa ter faces. Todas as faces são CCW vistas de
// fora, com normal ±X/±Y; a UV lateral vai de 0 a 1 na horizontal e de 0 a
// height / tileSize na vertical. Sem o fundo (z = 0, nunca visível).
// Retorna geometria vazia se height não for positivo e finito.
MeshData BuildTileBlocks(const TileMap& map, Tile type, float height);
