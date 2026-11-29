#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Geometry.h"

// Texto de HUD em fonte de pixels 3x5 (sem OpenGL, testável sem contexto).
// Suporta dígitos, letras A-Z (minúsculas viram maiúsculas, exceto 'x', que é o
// sinal de multiplicação), ':', '.', '+', '-', '>', '%' e espaço; outros
// caracteres viram espaço.
namespace hud {

constexpr int GLYPH_HEIGHT = 5;
constexpr int GLYPH_SPACING = 1; // colunas vazias entre caracteres

enum class TextAlign { Left, Right };

// true se o caractere tem glifo próprio (não cai no espaço).
bool HasGlyph(char c);

// Formata segundos como "MM:SS.cc" (centésimos truncados, nunca arredondados
// para cima: 59.999 vira "00:59.99"). Negativos e NaN viram zero; o máximo
// exibido é "99:59.99".
std::string FormatTimer(float seconds);

// Largura do texto em pixels da fonte (sem escala).
int TextWidth(const std::string& text);

// Retângulos (em unidades de tela) dos pixels acesos do texto, com cada pixel da
// fonte medindo `pixelSize`. `anchor` é o canto superior direito (Right) ou
// esquerdo (Left) do texto. Y cresce para cima.
std::vector<Rect> LayoutText(const std::string& text, const glm::vec2& anchor, float pixelSize,
                             TextAlign align = TextAlign::Right);

} // namespace hud
