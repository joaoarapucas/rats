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
