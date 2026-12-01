#pragma once

#include <string>

// Formatação de textos do HUD (sem OpenGL, testável sem contexto). O desenho
// do texto fica com as fontes TrueType (Font.h).
namespace hud {

// Formata segundos como "MM:SS.cc" (centésimos truncados, nunca arredondados
// para cima: 59.999 vira "00:59.99"). Negativos e NaN viram zero; o máximo
// exibido é "99:59.99".
std::string FormatTimer(float seconds);

} // namespace hud
