#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "Theme.h"

// Fontes TrueType (via stb_truetype) sem OpenGL: métricas, layout e o atlas de
// glifos em memória (R8). O renderer só envia o atlas para a GPU.
//
// Tamanho do texto é dado pela altura das maiúsculas em pixels ("capPx"), não
// pelo corpo da fonte: assim fontes diferentes com o mesmo capPx ficam
// visualmente do mesmo tamanho e o layout da interface independe da fonte.
//
// Cobertura: Latin-1 (U+0020..U+00FF). Glifo ausente na fonte pedida cai, nesta
// ordem, no acento dobrado (ã -> a) na mesma fonte, no mesmo caractere na fonte
// Body e, por fim, em '?'.

// Decodifica UTF-8. Sequências inválidas viram U+FFFD (um por byte inválido).
std::vector<std::uint32_t> Utf8Decode(std::string_view text);

// Letra acentuada Latin-1 -> letra sem acento (À -> A, ç -> c, ñ -> n...).
// Outros codepoints voltam inalterados.
std::uint32_t FoldAccent(std::uint32_t codepoint);

// Um glifo posicionado: retângulo em pixels de tela (Y para cima) e as
// coordenadas do atlas nos cantos `min` e `max` (v = 0 na primeira linha do
// bitmap, então uvMin.y > uvMax.y).
struct GlyphQuad
{
    glm::vec2 min{0.0f}, max{0.0f};
    glm::vec2 uvMin{0.0f}, uvMax{0.0f};
};

class FontSet
{
public:
    FontSet();
    ~FontSet();
    FontSet(const FontSet&) = delete;
    FontSet& operator=(const FontSet&) = delete;

    // Lê os quatro arquivos de theme::FONT_FILES em `directory`. Não monta o atlas.
    bool Load(const std::string& directory, std::string& error);
    bool IsLoaded() const;

    // Largura (pixels) do texto com maiúsculas de `capPx` pixels de altura.
    float Measure(std::string_view utf8, theme::FontRole role, float capPx) const;

    // Descida abaixo da linha de base, em frações da altura das maiúsculas.
    float DescentRatio(theme::FontRole role) const;

    // true se todo caractere tem glifo próprio (na fonte pedida, dobrando o
    // acento ou na Body); false se algum cairia no '?'.
    bool CanRender(std::string_view utf8, theme::FontRole role) const;

    // Monta o atlas (todas as fontes num bitmap R8). Necessário antes de Layout.
    bool BakeAtlas(std::string& error);
    bool IsBaked() const;
    int AtlasWidth() const;
    int AtlasHeight() const;
    const std::vector<std::uint8_t>& AtlasPixels() const;

    // Glifos do texto com a linha de base começando em `origin` (pixels, Y para
    // cima). `scaleY` achata ou estica na vertical em torno da linha de base.
    // Espaços não geram quads. Exige BakeAtlas.
    void Layout(std::string_view utf8, theme::FontRole role, float capPx, const glm::vec2& origin,
                std::vector<GlyphQuad>& out, float scaleY = 1.0f) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
