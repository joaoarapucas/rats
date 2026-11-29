#include "HudText.h"

#include <cmath>
#include <cstdio>

namespace hud {

namespace {

struct Glyph
{
    int width;
    const char* rows[GLYPH_HEIGHT]; // de cima para baixo; '#' = pixel aceso
};

const Glyph DIGITS[10] = {
    {3, {"###", "#.#", "#.#", "#.#", "###"}},
    {3, {".#.", "##.", ".#.", ".#.", "###"}},
    {3, {"###", "..#", "###", "#..", "###"}},
    {3, {"###", "..#", "###", "..#", "###"}},
    {3, {"#.#", "#.#", "###", "..#", "..#"}},
    {3, {"###", "#..", "###", "..#", "###"}},
    {3, {"###", "#..", "###", "#.#", "###"}},
    {3, {"###", "..#", "..#", "..#", "..#"}},
    {3, {"###", "#.#", "###", "#.#", "###"}},
    {3, {"###", "#.#", "###", "..#", "###"}},
};
const Glyph LETTERS[26] = {
    {3, {".#.", "#.#", "###", "#.#", "#.#"}}, // A
    {3, {"##.", "#.#", "##.", "#.#", "##."}}, // B
    {3, {".##", "#..", "#..", "#..", ".##"}}, // C
    {3, {"##.", "#.#", "#.#", "#.#", "##."}}, // D
    {3, {"###", "#..", "##.", "#..", "###"}}, // E
    {3, {"###", "#..", "##.", "#..", "#.."}}, // F
    {3, {".##", "#..", "#.#", "#.#", ".##"}}, // G
    {3, {"#.#", "#.#", "###", "#.#", "#.#"}}, // H
    {3, {"###", ".#.", ".#.", ".#.", "###"}}, // I
    {3, {"..#", "..#", "..#", "#.#", ".#."}}, // J
    {3, {"#.#", "#.#", "##.", "#.#", "#.#"}}, // K
    {3, {"#..", "#..", "#..", "#..", "###"}}, // L
    {3, {"#.#", "###", "###", "#.#", "#.#"}}, // M
    {3, {"##.", "#.#", "#.#", "#.#", "#.#"}}, // N
    {3, {".#.", "#.#", "#.#", "#.#", ".#."}}, // O
    {3, {"##.", "#.#", "##.", "#..", "#.."}}, // P
    {3, {".#.", "#.#", "#.#", "##.", ".##"}}, // Q
    {3, {"##.", "#.#", "##.", "#.#", "#.#"}}, // R
    {3, {".##", "#..", ".#.", "..#", "##."}}, // S
    {3, {"###", ".#.", ".#.", ".#.", ".#."}}, // T
    {3, {"#.#", "#.#", "#.#", "#.#", "###"}}, // U
    {3, {"#.#", "#.#", "#.#", "#.#", ".#."}}, // V
    {3, {"#.#", "#.#", "###", "###", "#.#"}}, // W
    {3, {"#.#", "#.#", ".#.", "#.#", "#.#"}}, // X
    {3, {"#.#", "#.#", ".#.", ".#.", ".#."}}, // Y
    {3, {"###", "..#", ".#.", "#..", "###"}}, // Z
};
const Glyph TIMES = {3, {"...", "#.#", ".#.", "#.#", "..."}};
const Glyph PLUS = {3, {"...", ".#.", "###", ".#.", "..."}};
const Glyph MINUS = {3, {"...", "...", "###", "...", "..."}};
const Glyph GREATER = {3, {"#..", ".#.", "..#", ".#.", "#.."}};
const Glyph PERCENT = {3, {"#.#", "..#", ".#.", "#..", "#.#"}};
const Glyph COLON = {1, {".", "#", ".", "#", "."}};
const Glyph DOT = {1, {".", ".", ".", ".", "#"}};
const Glyph SPACE = {3, {"...", "...", "...", "...", "..."}};

const Glyph& GlyphFor(char c)
{
    if (c >= '0' && c <= '9') return DIGITS[c - '0'];
    if (c == 'x') return TIMES;
    if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
    if (c >= 'a' && c <= 'z') return LETTERS[c - 'a'];
    switch (c) {
    case ':': return COLON;
    case '.': return DOT;
    case '+': return PLUS;
    case '-': return MINUS;
    case '>': return GREATER;
    case '%': return PERCENT;
    default: return SPACE;
    }
}

} // namespace

bool HasGlyph(char c)
{
    return &GlyphFor(c) != &SPACE;
}

std::string FormatTimer(float seconds)
{
    constexpr long MAX_CENTIS = 99L * 60L * 100L + 59L * 100L + 99L;
    long centis = 0;
    if (std::isfinite(seconds) && seconds > 0.0f) {
        // double evita perder centésimos em tempos longos; floor trunca
        double c = std::floor(static_cast<double>(seconds) * 100.0 + 1e-6);
        centis = (c >= static_cast<double>(MAX_CENTIS)) ? MAX_CENTIS : static_cast<long>(c);
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%02ld:%02ld.%02ld", centis / 6000, (centis / 100) % 60, centis % 100);
    return buffer;
}

int TextWidth(const std::string& text)
{
    int width = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        width += GlyphFor(text[i]).width;
        if (i + 1 < text.size()) width += GLYPH_SPACING;
    }
    return width;
}

std::vector<Rect> LayoutText(const std::string& text, const glm::vec2& anchor, float pixelSize, TextAlign align)
{
    std::vector<Rect> pixels;
    const float half = pixelSize * 0.5f;
    const glm::vec2 topRight = anchor; // y do topo; x ajustado abaixo
    float x = (align == TextAlign::Right) ? anchor.x - static_cast<float>(TextWidth(text)) * pixelSize
                                          : anchor.x; // borda esquerda do glifo atual
    for (char c : text) {
        const Glyph& g = GlyphFor(c);
        for (int row = 0; row < GLYPH_HEIGHT; ++row) {
            for (int col = 0; col < g.width; ++col) {
                if (g.rows[row][col] != '#') continue;
                glm::vec2 center(x + (static_cast<float>(col) + 0.5f) * pixelSize,
                                 topRight.y - (static_cast<float>(row) + 0.5f) * pixelSize);
                pixels.push_back({center, glm::vec2(half)});
            }
        }
        x += static_cast<float>(g.width + GLYPH_SPACING) * pixelSize;
    }
    return pixels;
}

} // namespace hud
