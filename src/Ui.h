#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "Game.h"
#include "Geometry.h"

// Interface em pixels de tela (sem OpenGL, testável sem contexto).
// Origem no canto inferior esquerdo da janela, Y para cima. O main apenas
// desenha cada retângulo na ordem devolvida (os primeiros ficam atrás).

enum class UiTag { Panel, Highlight, Text, Swatch, Cursor, BarBack, BarFill, Timer, Marker };

struct UiRect
{
    Rect rect;
    glm::vec3 color{1.0f};
    UiTag tag = UiTag::Text;
};

// `planProgress` em [0, 1]: fração do trabalho em background já feito (Preparing e Resolving).
std::vector<UiRect> BuildScreenUi(const Game& game, const glm::vec2& screen, float planProgress);

// Tamanho de um pixel da fonte do HUD (cronômetro, aposta) para a tela: segue a
// altura, mas encolhe em janelas estreitas para o selo e o cronômetro não se tocarem.
float HudPixelSize(const glm::vec2& screen);
