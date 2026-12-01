// Testes das fontes TrueType (métricas, fallback de glifos, atlas e layout)
// e do gravador de PNG. Sem OpenGL; lê assets/fonts/ a partir da raiz do repo.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Font.h"
#include "PngWriter.h"
#include "TestCheck.h"

using theme::FontRole;

namespace {

const FontRole ALL_ROLES[] = {FontRole::Display, FontRole::Shadow, FontRole::Marquee, FontRole::Body};

void TestUtf8()
{
    CHECK(Utf8Decode("") .empty());
    CHECK((Utf8Decode("AB") == std::vector<std::uint32_t>{'A', 'B'}));
    CHECK((Utf8Decode("ação") == std::vector<std::uint32_t>{'a', 0xE7, 0xE3, 'o'}));
    CHECK((Utf8Decode("\xE2\x82\xAC") == std::vector<std::uint32_t>{0x20AC}));      // €
    CHECK((Utf8Decode("\xF0\x9F\x8E\xB0") == std::vector<std::uint32_t>{0x1F3B0})); // 🎰
    // Byte de continuação solto, sequência truncada, forma longa demais e substituto
    CHECK((Utf8Decode("\x80" "A") == std::vector<std::uint32_t>{0xFFFD, 'A'}));
    CHECK((Utf8Decode("A\xC3") == std::vector<std::uint32_t>{'A', 0xFFFD}));
    CHECK((Utf8Decode("\xC0\xAF").front() == 0xFFFD));
    CHECK((Utf8Decode("\xED\xA0\x80").front() == 0xFFFD));
    CHECK((Utf8Decode("\xC3" "A") == std::vector<std::uint32_t>{0xFFFD, 'A'})); // continuação inválida

    CHECK(FoldAccent(0xE3) == 'a');  // ã
    CHECK(FoldAccent(0xC7) == 'C');  // Ç
    CHECK(FoldAccent(0xC9) == 'E');  // É
    CHECK(FoldAccent(0xD5) == 'O');  // Õ
    CHECK(FoldAccent(0xFA) == 'u');  // ú
    CHECK(FoldAccent(0xD7) == 0xD7); // × não tem letra
    CHECK(FoldAccent('A') == 'A');
    CHECK(FoldAccent(0x20AC) == 0x20AC);
}

void TestMetrics(FontSet& fonts)
{
    // Todas as fontes: mesmo capPx -> texto em escala comparável
    for (FontRole role : ALL_ROLES) {
        const float w10 = fonts.Measure("CORRIDA 1", role, 10.0f);
        const float w20 = fonts.Measure("CORRIDA 1", role, 20.0f);
        CHECK(w10 > 0.0f);
        CHECK(std::abs(w20 - 2.0f * w10) < 0.01f * w20); // linear no tamanho
        CHECK(fonts.Measure("CORRIDA 12", role, 10.0f) > w10); // monotônico
        CHECK(fonts.Measure("", role, 10.0f) == 0.0f);
        // Largura média por letra maiúscula entre 0.4 e 1.6 da altura
        const float perChar = fonts.Measure("ABCDEFGHIJ", role, 10.0f) / 10.0f;
        CHECK(perChar > 4.0f && perChar < 16.0f);
        CHECK(fonts.DescentRatio(role) >= 0.0f && fonts.DescentRatio(role) < 1.0f);
    }
    CHECK(fonts.Measure("ABC", FontRole::Body, 0.0f) == 0.0f);
}

void TestCoverage(FontSet& fonts)
{
    // A Body (Times New Normal) tem todo o português
    CHECK(fonts.CanRender("Ações, Apostas, Calculando odds: ÁÉÍÓÚ ÂÊÔ ÃÕ Ç àéíóú âêô ãõ ç", FontRole::Body));
    CHECK(fonts.CanRender("» $ % + - x 0123456789 ! ? . : ,", FontRole::Body));
    // As fontes de cassino não têm acentos nem vários sinais: dobram o acento ou caem na Body
    for (FontRole role : {FontRole::Display, FontRole::Shadow, FontRole::Marquee}) {
        CHECK(fonts.CanRender("APOSTAS AÇÕES DIFÍCIL 777", role));
        CHECK(fonts.CanRender("ODD 2.50 $ + - %", role));
        CHECK(fonts.CanRender("Apostas ação", role));
        // Fora do Latin-1 e bytes inválidos: '?'
        CHECK(!fonts.CanRender("\xE2\x82\xAC", role));
        CHECK(!fonts.CanRender("\x80", role));
    }
    // Dobrar o acento mantém a largura da letra base na fonte de cassino
    CHECK(std::abs(fonts.Measure("AÇÃO", FontRole::Display, 10.0f) - fonts.Measure("ACAO", FontRole::Display, 10.0f)) <
          1e-3f);
}

void TestAtlasAndLayout(FontSet& fonts)
{
    std::vector<GlyphQuad> quads;
    fonts.Layout("AB", FontRole::Body, 10.0f, {0.0f, 0.0f}, quads);
    CHECK(quads.empty()); // sem atlas, sem layout

    std::string error;
    CHECK(fonts.BakeAtlas(error));
    CHECK(fonts.IsBaked());
    CHECK(fonts.AtlasWidth() > 0 && fonts.AtlasHeight() > 0);
    CHECK(fonts.AtlasPixels().size() ==
          static_cast<std::size_t>(fonts.AtlasWidth()) * static_cast<std::size_t>(fonts.AtlasHeight()));
    std::size_t lit = 0;
    for (std::uint8_t v : fonts.AtlasPixels()) lit += v > 128;
    CHECK(lit > 10000); // tem glifos desenhados

    for (FontRole role : ALL_ROLES) {
        const std::string text = "RATS 7 ODD 2.50 Ação";
        const glm::vec2 origin(100.0f, 50.0f);
        const float cap = 30.0f;
        quads.clear();
        fonts.Layout(text, role, cap, origin, quads);
        CHECK(quads.size() == 16); // 20 caracteres menos 4 espaços
        bool uvInside = true, ordered = true, sane = true;
        float lastX = -1e9f, right = origin.x;
        for (const GlyphQuad& q : quads) {
            uvInside &= q.uvMin.x >= 0.0f && q.uvMax.x <= 1.0f && q.uvMax.y >= 0.0f && q.uvMin.y <= 1.0f;
            uvInside &= q.uvMax.x > q.uvMin.x && q.uvMin.y > q.uvMax.y;
            ordered &= q.min.x >= lastX - cap; // podem se sobrepor um pouco (itálico, kerning)
            lastX = q.min.x;
            sane &= q.max.x > q.min.x && q.max.y > q.min.y;
            sane &= q.max.y <= origin.y + cap * 1.6f && q.min.y >= origin.y - cap * 0.9f;
            right = std::max(right, q.max.x);
        }
        CHECK(uvInside);
        CHECK(ordered);
        CHECK(sane);
        // O layout termina perto da largura medida
        const float measured = fonts.Measure(text, role, cap);
        CHECK(std::abs((right - origin.x) - measured) < cap * 0.8f);

        // Achatado: mesma largura, metade da altura
        std::vector<GlyphQuad> squashed;
        fonts.Layout(text, role, cap, origin, squashed, 0.5f);
        CHECK(squashed.size() == quads.size());
        CHECK(std::abs(squashed[0].min.x - quads[0].min.x) < 1e-3f);
        CHECK(std::abs((squashed[0].max.y - origin.y) - 0.5f * (quads[0].max.y - origin.y)) < 1e-3f);
    }
    // O 'H' tem altura ~capPx
    quads.clear();
    fonts.Layout("H", FontRole::Body, 40.0f, {0.0f, 0.0f}, quads);
    CHECK(quads.size() == 1);
    CHECK(std::abs(quads[0].max.y - 40.0f) < 3.0f && std::abs(quads[0].min.y) < 3.0f);
}

void TestMissingFonts()
{
    FontSet fonts;
    std::string error;
    CHECK(!fonts.Load("assets/nao-existe", error));
    CHECK(!error.empty());
    CHECK(!fonts.IsLoaded());
    CHECK(fonts.Measure("ABC", FontRole::Body, 10.0f) == 0.0f);
    CHECK(!fonts.CanRender("ABC", FontRole::Body));
    CHECK(!fonts.BakeAtlas(error));
}

void TestPng()
{
    const std::uint8_t iend[] = {'I', 'E', 'N', 'D'};
    CHECK(png::Crc32(iend, 4) == 0xAE426082u);
    const std::string wiki = "Wikipedia";
    CHECK(png::Adler32(reinterpret_cast<const std::uint8_t*>(wiki.data()), wiki.size()) == 0x11E60398u);

    std::vector<std::uint8_t> rgba(3 * 2 * 4, 200);
    const std::vector<std::uint8_t> data = png::Encode(3, 2, 4, rgba);
    CHECK(data.size() > 8 + 25 + 12);
    CHECK(data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G');
    // IHDR logo depois da assinatura, largura 3 e altura 2 em big-endian
    CHECK(data[12] == 'I' && data[13] == 'H' && data[14] == 'D' && data[15] == 'R');
    CHECK(data[19] == 3 && data[23] == 2 && data[24] == 8 && data[25] == 6);
    // Termina no IEND com o CRC conhecido
    const std::size_t n = data.size();
    CHECK(data[n - 8] == 'I' && data[n - 7] == 'E' && data[n - 6] == 'N' && data[n - 5] == 'D');
    CHECK(data[n - 4] == 0xAE && data[n - 3] == 0x42 && data[n - 2] == 0x60 && data[n - 1] == 0x82);
    // Imagem maior que um bloco stored (65535 bytes) continua válida
    std::vector<std::uint8_t> big(300 * 300, 7);
    CHECK(!png::Encode(300, 300, 1, big).empty());
    // Buffer do tamanho errado ou canais inválidos
    CHECK(png::Encode(3, 3, 4, rgba).empty());
    CHECK(png::Encode(3, 2, 3, rgba).empty());
    CHECK(png::Encode(0, 2, 4, rgba).empty());
}

} // namespace

int main()
{
    TestUtf8();
    TestMissingFonts();
    TestPng();
    FontSet fonts;
    std::string error;
    CHECK(fonts.Load("assets/fonts", error));
    if (!fonts.IsLoaded()) {
        std::fprintf(stderr, "fontes: %s\n", error.c_str());
        return TestSummary("FontTest");
    }
    TestMetrics(fonts);
    TestCoverage(fonts);
    TestAtlasAndLayout(fonts);
    return TestSummary("FontTest");
}
