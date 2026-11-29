// Testes do texto de HUD (não precisam de contexto OpenGL).
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include "HudText.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++checks;                                                                   \
        if (!(cond)) {                                                              \
            ++failures;                                                             \
            std::fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                           \
    } while (0)

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

void TestFormatTimer()
{
    CHECK(hud::FormatTimer(0.0f) == "00:00.00");
    CHECK(hud::FormatTimer(1.5f) == "00:01.50");
    CHECK(hud::FormatTimer(0.05f) == "00:00.05");
    CHECK(hud::FormatTimer(59.999f) == "00:59.99");   // trunca, não vira 01:00.00
    CHECK(hud::FormatTimer(60.0f) == "01:00.00");
    CHECK(hud::FormatTimer(125.25f) == "02:05.25");
    CHECK(hud::FormatTimer(978.0f) == "16:18.00");
    CHECK(hud::FormatTimer(5999.99f) == "99:59.99");
    CHECK(hud::FormatTimer(1e9f) == "99:59.99");      // satura
    CHECK(hud::FormatTimer(-3.0f) == "00:00.00");
    CHECK(hud::FormatTimer(std::numeric_limits<float>::quiet_NaN()) == "00:00.00");
    CHECK(hud::FormatTimer(std::numeric_limits<float>::infinity()) == "00:00.00");

    // Sempre 8 caracteres: a largura do cronômetro não "pula" durante a corrida
    for (float s = 0.0f; s < 4000.0f; s += 7.31f) CHECK(hud::FormatTimer(s).size() == 8);
}

void TestTextWidth()
{
    CHECK(hud::TextWidth("") == 0);
    CHECK(hud::TextWidth("0") == 3);
    CHECK(hud::TextWidth("00") == 7);            // 3 + 1 + 3
    CHECK(hud::TextWidth(":") == 1);
    CHECK(hud::TextWidth("00:00.00") == 6 * 3 + 2 * 1 + 7 * hud::GLYPH_SPACING);
    CHECK(hud::TextWidth("?") == hud::TextWidth(" ")); // desconhecido = espaço
}

void TestLayout()
{
    // "8" acende 13 pixels, "1" acende 8, ":" acende 2, "." acende 1
    CHECK(hud::LayoutText("8", {0, 0}, 1.0f).size() == 13);
    CHECK(hud::LayoutText("1", {0, 0}, 1.0f).size() == 8);
    CHECK(hud::LayoutText(":", {0, 0}, 1.0f).size() == 2);
    CHECK(hud::LayoutText(".", {0, 0}, 1.0f).size() == 1);
    CHECK(hud::LayoutText(" ", {0, 0}, 1.0f).empty());
    CHECK(hud::LayoutText("", {0, 0}, 1.0f).empty());

    // Alinhado pelo canto superior direito, sem sair da caixa do texto
    const float px = 4.0f;
    const glm::vec2 anchor(1000.0f, 700.0f);
    const std::string text = "12:34.56";
    auto rects = hud::LayoutText(text, anchor, px);
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const Rect& r : rects) {
        CHECK(Near(r.halfSize.x, px * 0.5f) && Near(r.halfSize.y, px * 0.5f));
        minX = std::fmin(minX, r.Min().x);
        maxX = std::fmax(maxX, r.Max().x);
        minY = std::fmin(minY, r.Min().y);
        maxY = std::fmax(maxY, r.Max().y);
    }
    CHECK(Near(maxX, anchor.x));                                   // termina no canto direito ("6" tem coluna direita acesa)
    CHECK(Near(minX, anchor.x - hud::TextWidth(text) * px));       // "1" não acende a coluna esquerda na linha 0, mas sim na 1
    CHECK(Near(maxY, anchor.y));
    CHECK(Near(minY, anchor.y - hud::GLYPH_HEIGHT * px));

    // Pixels não se sobrepõem
    bool disjoint = true;
    for (std::size_t i = 0; i < rects.size(); ++i)
        for (std::size_t j = i + 1; j < rects.size(); ++j) disjoint &= !Overlaps(rects[i], rects[j]);
    CHECK(disjoint);

    // O ponto fica na linha de baixo
    auto dot = hud::LayoutText(".", {10.0f, 10.0f}, 2.0f);
    CHECK(dot.size() == 1 && Near(dot[0].center.x, 9.0f) && Near(dot[0].center.y, 10.0f - 4.5f * 2.0f));
}

void TestLettersAndAlign()
{
    for (char c = 'A'; c <= 'Z'; ++c) {
        CHECK(hud::HasGlyph(c));
        CHECK(!hud::LayoutText(std::string(1, c), {0, 0}, 1.0f).empty());
        CHECK(hud::TextWidth(std::string(1, c)) == 3);
    }
    for (char c : std::string("0123456789:.+->%x")) CHECK(hud::HasGlyph(c));
    CHECK(!hud::HasGlyph(' ') && !hud::HasGlyph('?') && !hud::HasGlyph('@'));

    // Minúsculas viram maiúsculas, exceto 'x' (sinal de multiplicação)
    auto lower = hud::LayoutText("abc", {0, 0}, 1.0f);
    auto upper = hud::LayoutText("ABC", {0, 0}, 1.0f);
    CHECK(lower.size() == upper.size());
    CHECK(hud::LayoutText("x", {0, 0}, 1.0f).size() != hud::LayoutText("X", {0, 0}, 1.0f).size());

    // Letras distintas não compartilham o mesmo desenho (O x 0, S x 5, B x 8, I x 1, Z x 2)
    auto pattern = [](char c) {
        std::string bits;
        for (const Rect& r : hud::LayoutText(std::string(1, c), {0, 0}, 1.0f))
            bits += std::to_string(static_cast<int>(r.center.x * 2)) + "," + std::to_string(static_cast<int>(r.center.y * 2)) + ";";
        return bits;
    };
    std::string all = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    bool unique = true;
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = i + 1; j < all.size(); ++j) unique &= pattern(all[i]) != pattern(all[j]);
    CHECK(unique);

    // Alinhamento à esquerda começa no anchor; à direita termina nele
    const std::string text = "ODD 3.40";
    auto left = hud::LayoutText(text, {100.0f, 50.0f}, 2.0f, hud::TextAlign::Left);
    auto right = hud::LayoutText(text, {100.0f, 50.0f}, 2.0f, hud::TextAlign::Right);
    float minLeft = 1e9f, maxRight = -1e9f;
    for (const Rect& r : left) minLeft = std::fmin(minLeft, r.Min().x);
    for (const Rect& r : right) maxRight = std::fmax(maxRight, r.Max().x);
    CHECK(Near(minLeft, 100.0f));    // 'O' acende a coluna esquerda
    CHECK(Near(maxRight, 100.0f));   // '0' acende a coluna direita
    CHECK(left.size() == right.size());
    CHECK(Near(left[0].center.x - right[0].center.x, hud::TextWidth(text) * 2.0f));
}

} // namespace

int main()
{
    TestFormatTimer();
    TestTextWidth();
    TestLayout();
    TestLettersAndAlign();

    std::printf("HudTextTest: %d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
