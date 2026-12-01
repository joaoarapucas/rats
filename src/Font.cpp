#include "Font.h"

#include <array>
#include <fstream>
#include <iterator>

#include "stb/stb_truetype.h"

namespace {

constexpr std::uint32_t FIRST_CODEPOINT = 32;
constexpr std::uint32_t LAST_CODEPOINT = 255;
constexpr std::uint32_t REPLACEMENT = 0xFFFD;

// Atlas: corpo de 96 px (maiúsculas com ~66 px) dá folga para títulos grandes;
// o renderer gera mipmaps para os tamanhos pequenos. O espaçamento entre glifos
// evita que os níveis de mipmap misturem vizinhos.
constexpr float BAKE_PIXEL_HEIGHT = 96.0f;
constexpr int ATLAS_SIZE = 2048;
constexpr int ATLAS_PADDING = 6;

bool InAtlasRange(std::uint32_t cp)
{
    return cp >= FIRST_CODEPOINT && cp <= LAST_CODEPOINT && !(cp >= 127 && cp < 160);
}

} // namespace

std::vector<std::uint32_t> Utf8Decode(std::string_view text)
{
    std::vector<std::uint32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto b0 = static_cast<unsigned char>(text[i]);
        int extra = 0;
        std::uint32_t cp = 0;
        if (b0 < 0x80) {
            cp = b0;
        } else if ((b0 & 0xE0) == 0xC0) {
            extra = 1;
            cp = b0 & 0x1Fu;
        } else if ((b0 & 0xF0) == 0xE0) {
            extra = 2;
            cp = b0 & 0x0Fu;
        } else if ((b0 & 0xF8) == 0xF0) {
            extra = 3;
            cp = b0 & 0x07u;
        } else {
            out.push_back(REPLACEMENT);
            ++i;
            continue;
        }
        if (i + static_cast<std::size_t>(extra) >= text.size()) {
            // Sequência truncada no fim do texto
            out.push_back(REPLACEMENT);
            ++i;
            continue;
        }
        bool valid = true;
        for (int k = 1; k <= extra; ++k) {
            const auto b = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if ((b & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (b & 0x3Fu);
        }
        // Formas longas demais, substitutos UTF-16 e acima de U+10FFFF são inválidos
        static const std::uint32_t MIN_FOR_LENGTH[] = {0, 0x80, 0x800, 0x10000};
        if (valid && (cp < MIN_FOR_LENGTH[extra] || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF)) valid = false;
        if (!valid) {
            out.push_back(REPLACEMENT);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += static_cast<std::size_t>(extra) + 1;
    }
    return out;
}

std::uint32_t FoldAccent(std::uint32_t cp)
{
    if (cp < 0xC0 || cp > 0xFF) return cp;
    // Tabela de U+00C0 a U+00FF; '\0' = sem equivalente
    static const char TABLE[] = "AAAAAAACEEEEIIII"  // C0-CF (Æ -> A)
                                "DNOOOOO\0OUUUUYTs" // D0-DF (× sem dobra, Ø -> O, Þ -> T, ß -> s)
                                "aaaaaaaceeeeiiii"  // E0-EF
                                "dnooooo\0ouuuuyty"; // F0-FF
    const char folded = TABLE[cp - 0xC0];
    return folded ? static_cast<std::uint32_t>(static_cast<unsigned char>(folded)) : cp;
}

struct FontSet::Impl
{
    struct Face
    {
        std::vector<unsigned char> data;
        stbtt_fontinfo info{};
        float capUnits = 1.0f;     // altura do 'H' em unidades da fonte
        float descentUnits = 0.0f; // positivo
        std::array<bool, 256> has{};
        std::array<stbtt_packedchar, 256> packed{};
        float bakeScale = 1.0f;

        // Escala unidades da fonte -> pixels com maiúsculas de capPx
        float Scale(float capPx) const { return capPx / capUnits; }
    };

    struct Resolved
    {
        int face;
        std::uint32_t cp;
        bool exact; // false: caiu no '?'
    };

    std::array<Face, theme::FONT_ROLE_COUNT> faces;
    bool loaded = false;
    bool baked = false;
    std::vector<std::uint8_t> atlas;

    Resolved Resolve(int role, std::uint32_t cp) const
    {
        const int body = static_cast<int>(theme::FontRole::Body);
        auto has = [&](int f, std::uint32_t c) { return InAtlasRange(c) && faces[static_cast<std::size_t>(f)].has[c]; };
        if (has(role, cp)) return {role, cp, true};
        const std::uint32_t folded = FoldAccent(cp);
        if (folded != cp && has(role, folded)) return {role, folded, true};
        if (has(body, cp)) return {body, cp, true};
        if (has(role, '?')) return {role, '?', false};
        return {body, '?', false};
    }

    // Avanço do caractere `cp` seguido de `next` (com kerning se forem da mesma fonte)
    float Advance(const Resolved& r, const Resolved* next, float capPx) const
    {
        const Face& f = faces[static_cast<std::size_t>(r.face)];
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&f.info, static_cast<int>(r.cp), &advance, &lsb);
        float units = static_cast<float>(advance);
        if (next && next->face == r.face)
            units += static_cast<float>(
                stbtt_GetCodepointKernAdvance(&f.info, static_cast<int>(r.cp), static_cast<int>(next->cp)));
        return units * f.Scale(capPx);
    }
};

FontSet::FontSet() : impl(std::make_unique<Impl>()) {}
FontSet::~FontSet() = default;

bool FontSet::IsLoaded() const { return impl->loaded; }
bool FontSet::IsBaked() const { return impl->baked; }
int FontSet::AtlasWidth() const { return impl->baked ? ATLAS_SIZE : 0; }
int FontSet::AtlasHeight() const { return impl->baked ? ATLAS_SIZE : 0; }
const std::vector<std::uint8_t>& FontSet::AtlasPixels() const { return impl->atlas; }

bool FontSet::Load(const std::string& directory, std::string& error)
{
    impl = std::make_unique<Impl>();
    for (int role = 0; role < theme::FONT_ROLE_COUNT; ++role) {
        const std::string path = directory + "/" + theme::FONT_FILES[role];
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            error = "fonte nao encontrada: " + path;
            return false;
        }
        Impl::Face& face = impl->faces[static_cast<std::size_t>(role)];
        face.data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        const int offset = stbtt_GetFontOffsetForIndex(face.data.data(), 0);
        if (face.data.empty() || offset < 0 || !stbtt_InitFont(&face.info, face.data.data(), offset)) {
            error = "fonte invalida: " + path;
            return false;
        }
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (!stbtt_GetCodepointBox(&face.info, 'H', &x0, &y0, &x1, &y1) || y1 <= 0) {
            error = "fonte sem 'H' (altura das maiusculas): " + path;
            return false;
        }
        face.capUnits = static_cast<float>(y1);
        int ascent = 0, descent = 0, gap = 0;
        stbtt_GetFontVMetrics(&face.info, &ascent, &descent, &gap);
        face.descentUnits = static_cast<float>(-descent);
        for (std::uint32_t cp = FIRST_CODEPOINT; cp <= LAST_CODEPOINT; ++cp)
            face.has[cp] = InAtlasRange(cp) && stbtt_FindGlyphIndex(&face.info, static_cast<int>(cp)) != 0;
        face.has[' '] = true; // espaço sempre resolve (avanço próprio ou zero)
    }
    impl->loaded = true;
    return true;
}

float FontSet::DescentRatio(theme::FontRole role) const
{
    if (!impl->loaded) return 0.0f;
    const Impl::Face& f = impl->faces[static_cast<std::size_t>(role)];
    return f.descentUnits / f.capUnits;
}

float FontSet::Measure(std::string_view utf8, theme::FontRole role, float capPx) const
{
    if (!impl->loaded || capPx <= 0.0f) return 0.0f;
    const std::vector<std::uint32_t> cps = Utf8Decode(utf8);
    std::vector<Impl::Resolved> resolved;
    resolved.reserve(cps.size());
    for (std::uint32_t cp : cps) resolved.push_back(impl->Resolve(static_cast<int>(role), cp));
    float width = 0.0f;
    for (std::size_t i = 0; i < resolved.size(); ++i)
        width += impl->Advance(resolved[i], i + 1 < resolved.size() ? &resolved[i + 1] : nullptr, capPx);
    return width;
}

bool FontSet::CanRender(std::string_view utf8, theme::FontRole role) const
{
    if (!impl->loaded) return false;
    for (std::uint32_t cp : Utf8Decode(utf8))
        if (!impl->Resolve(static_cast<int>(role), cp).exact) return false;
    return true;
}

bool FontSet::BakeAtlas(std::string& error)
{
    if (!impl->loaded) {
        error = "fontes nao carregadas";
        return false;
    }
    impl->atlas.assign(static_cast<std::size_t>(ATLAS_SIZE) * ATLAS_SIZE, 0);
    stbtt_pack_context context;
    if (!stbtt_PackBegin(&context, impl->atlas.data(), ATLAS_SIZE, ATLAS_SIZE, 0, ATLAS_PADDING, nullptr)) {
        error = "stbtt_PackBegin falhou";
        return false;
    }
    stbtt_PackSetOversampling(&context, 1, 1);
    bool ok = true;
    for (Impl::Face& face : impl->faces) {
        std::vector<int> codepoints;
        for (std::uint32_t cp = FIRST_CODEPOINT + 1; cp <= LAST_CODEPOINT; ++cp) // sem o espaço
            if (face.has[cp]) codepoints.push_back(static_cast<int>(cp));
        std::vector<stbtt_packedchar> chars(codepoints.size());
        stbtt_pack_range range{};
        range.font_size = BAKE_PIXEL_HEIGHT;
        range.array_of_unicode_codepoints = codepoints.data();
        range.num_chars = static_cast<int>(codepoints.size());
        range.chardata_for_range = chars.data();
        if (!stbtt_PackFontRanges(&context, face.data.data(), 0, &range, 1)) ok = false;
        face.bakeScale = stbtt_ScaleForPixelHeight(&face.info, BAKE_PIXEL_HEIGHT);
        for (std::size_t i = 0; i < codepoints.size(); ++i)
            face.packed[static_cast<std::size_t>(codepoints[i])] = chars[i];
    }
    stbtt_PackEnd(&context);
    if (!ok) {
        error = "atlas de fontes pequeno demais";
        impl->atlas.clear();
        return false;
    }
    impl->baked = true;
    return true;
}

void FontSet::Layout(std::string_view utf8, theme::FontRole role, float capPx, const glm::vec2& origin,
                     std::vector<GlyphQuad>& out, float scaleY) const
{
    if (!impl->baked || capPx <= 0.0f) return;
    const std::vector<std::uint32_t> cps = Utf8Decode(utf8);
    std::vector<Impl::Resolved> resolved;
    resolved.reserve(cps.size());
    for (std::uint32_t cp : cps) resolved.push_back(impl->Resolve(static_cast<int>(role), cp));

    const float inv = 1.0f / static_cast<float>(ATLAS_SIZE);
    float penX = origin.x;
    for (std::size_t i = 0; i < resolved.size(); ++i) {
        const Impl::Resolved& r = resolved[i];
        const Impl::Face& face = impl->faces[static_cast<std::size_t>(r.face)];
        if (r.cp != ' ') {
            const stbtt_packedchar& p = face.packed[r.cp];
            // Offsets do atlas estão em pixels do corpo de bake, com Y para baixo
            const float k = face.Scale(capPx) / face.bakeScale;
            GlyphQuad q;
            q.min = {penX + p.xoff * k, origin.y - p.yoff2 * k * scaleY};
            q.max = {penX + p.xoff2 * k, origin.y - p.yoff * k * scaleY};
            q.uvMin = {static_cast<float>(p.x0) * inv, static_cast<float>(p.y1) * inv};
            q.uvMax = {static_cast<float>(p.x1) * inv, static_cast<float>(p.y0) * inv};
            if (p.x1 > p.x0 && p.y1 > p.y0) out.push_back(q);
        }
        penX += impl->Advance(r, i + 1 < resolved.size() ? &resolved[i + 1] : nullptr, capPx);
    }
}
