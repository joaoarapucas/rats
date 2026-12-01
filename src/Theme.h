#pragma once

#include <glm/glm.hpp>

// Identidade visual "cassino": a única fonte das cores e fontes do jogo.
// Cores em RGB linear [0, 1]. Valores de brilho (GLOW_*) acima de 1 fazem o
// elemento passar do limiar do bloom e "acender" como neon.
namespace theme {

// Paleta base
inline const glm::vec3 BLACK(0.035f, 0.030f, 0.030f);        // laca preta
inline const glm::vec3 INK(0.070f, 0.050f, 0.050f);          // painéis
inline const glm::vec3 RED(0.720f, 0.060f, 0.090f);          // vermelho roleta
inline const glm::vec3 DARK_RED(0.320f, 0.020f, 0.040f);
inline const glm::vec3 FELT(0.030f, 0.300f, 0.150f);         // feltro da mesa
inline const glm::vec3 DARK_FELT(0.015f, 0.150f, 0.075f);
inline const glm::vec3 EMERALD(0.100f, 0.620f, 0.340f);
inline const glm::vec3 GOLD(0.960f, 0.760f, 0.260f);
inline const glm::vec3 DARK_GOLD(0.560f, 0.400f, 0.120f);
inline const glm::vec3 IVORY(0.960f, 0.930f, 0.860f);        // texto
inline const glm::vec3 DIM_IVORY(0.620f, 0.580f, 0.520f);    // texto secundário

// Semântica
inline const glm::vec3 WIN = EMERALD + glm::vec3(0.15f, 0.20f, 0.10f);
inline const glm::vec3 LOSE(0.950f, 0.280f, 0.250f);

// Brilho (multiplicador de cor) dos elementos que acendem no bloom
constexpr float GLOW_NONE = 1.0f;
constexpr float GLOW_SOFT = 1.35f;   // títulos, odds
constexpr float GLOW_NEON = 2.2f;    // letreiros, 7 do jackpot
constexpr float GLOW_BULB = 3.0f;    // lâmpada acesa

// Mundo (mapa)
inline const glm::vec3 WORLD_FLOOR(0.040f, 0.330f, 0.170f);
inline const glm::vec3 WORLD_SPAWN(0.030f, 0.240f, 0.125f);
inline const glm::vec3 WORLD_WALL(0.130f, 0.020f, 0.035f);      // 2D: laca vinho
inline const glm::vec3 WORLD_WALL_SIDE(0.070f, 0.015f, 0.022f); // 3D: laterais quase pretas
inline const glm::vec3 WORLD_WALL_TOP(0.300f, 0.035f, 0.055f);  // 3D: tampo de laca vinho
constexpr float WORLD_WALL_TOP_GLOW = 1.0f;
inline const glm::vec3 WORLD_GATE(0.780f, 0.560f, 0.220f);       // latão
inline const glm::vec3 WORLD_GOAL(0.600f, 0.060f, 0.090f);       // vermelho: o queijo destaca
inline const glm::vec3 WORLD_TRAP(0.020f, 0.015f, 0.015f);
inline const glm::vec3 WORLD_BORDER(0.030f, 0.020f, 0.020f);

// Fontes (arquivos em assets/fonts/)
enum class FontRole : int { Display = 0, Shadow = 1, Marquee = 2, Body = 3 };
constexpr int FONT_ROLE_COUNT = 4;
inline const char* const FONT_FILES[FONT_ROLE_COUNT] = {
    "Casino.ttf",                // Display: títulos, odds, números grandes
    "CasinoShadow.ttf",          // Shadow: cabeçalhos com sombra embutida
    "Casino3DFilledMarquee.ttf", // Marquee: letreiros com lâmpadas
    "TimesNewNormal.ttf",        // Body: texto corrido (tem acentos)
};

} // namespace theme
