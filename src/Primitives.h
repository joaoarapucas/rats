#pragma once

#include "Vertex.h"

// Geradores de geometria básica. Não dependem de OpenGL.
// Todas as faces seguem a ordem anti-horária (CCW) vista de fora,
// compatível com glFrontFace(GL_CCW) e glCullFace(GL_BACK).
namespace primitives {

// Cubo centrado na origem, com aresta `size`.
// 24 vértices (4 por face, para normais e UVs independentes) e 36 índices.
// Retorna geometria vazia se size não for positivo e finito.
MeshData Cube(float size = 1.0f);

// Plano no eixo XZ, centrado na origem, com a face voltada para +Y.
// `uvRepeat` define quantas vezes a textura se repete em cada eixo.
// Retorna geometria vazia se width/depth não forem positivos e finitos.
MeshData Plane(float width = 1.0f, float depth = 1.0f, float uvRepeat = 1.0f);

} // namespace primitives
