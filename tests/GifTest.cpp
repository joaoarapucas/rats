#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "Gif.h"
#include "Race.h"
#include "TestCheck.h"

namespace {

// ---------------------------------------------------------------------------
// Gerador de GIFs para os testes (codificador LZW completo, independente do
// decodificador testado).
// ---------------------------------------------------------------------------

class BitWriter
{
public:
    void Write(int code, int size)
    {
        acc |= static_cast<std::uint32_t>(code) << count;
        count += size;
        while (count >= 8) {
            bytes.push_back(static_cast<std::uint8_t>(acc & 0xFF));
            acc >>= 8;
            count -= 8;
        }
    }
    std::vector<std::uint8_t> Finish()
    {
        if (count > 0) bytes.push_back(static_cast<std::uint8_t>(acc & 0xFF));
        acc = 0;
        count = 0;
        return bytes;
    }

private:
    std::vector<std::uint8_t> bytes;
    std::uint32_t acc = 0;
    int count = 0;
};

// `clearWhenFull` = false deixa a tabela cheia sem limpar (o decodificador
// precisa continuar em 12 bits sem criar entradas).
std::vector<std::uint8_t> LzwEncode(const std::vector<std::uint8_t>& indices, int minCodeSize, bool clearWhenFull)
{
    BitWriter out;
    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;
    int codeSize = minCodeSize + 1;
    int next = clearCode + 2;
    std::map<std::pair<int, int>, int> dict;

    out.Write(clearCode, codeSize);
    if (!indices.empty()) {
        int prefix = indices[0];
        for (std::size_t i = 1; i < indices.size(); ++i) {
            const int c = indices[i];
            auto it = dict.find({prefix, c});
            if (it != dict.end()) {
                prefix = it->second;
                continue;
            }
            out.Write(prefix, codeSize);
            if (next < 4096) {
                dict[{prefix, c}] = next++;
                if (next > (1 << codeSize) && codeSize < 12) ++codeSize;
            } else if (clearWhenFull) {
                out.Write(clearCode, codeSize);
                dict.clear();
                codeSize = minCodeSize + 1;
                next = clearCode + 2;
            }
            prefix = c;
        }
        out.Write(prefix, codeSize);
        // O decodificador cria uma entrada ao ler o último código
        if (next < 4096) {
            ++next;
            if (next > (1 << codeSize) && codeSize < 12) ++codeSize;
        }
    }
    out.Write(endCode, codeSize);
    return out.Finish();
}

struct Color
{
    std::uint8_t r, g, b;
};

struct TestFrame
{
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<std::uint8_t> indices; // ordem de exibição, linha a linha
    std::vector<Color> localPalette;   // vazio = usa a global
    int transparent = -1;
    int disposal = 0;
    int delayCs = 10;
    bool interlaced = false;
    bool control = true;               // escreve a extensão de controle gráfico
    bool clearWhenFull = true;
    int minCodeSize = 0;               // 0 = automático
};

int PaletteBits(std::size_t count)
{
    int bits = 0;
    while ((std::size_t(2) << bits) < count) ++bits;
    return bits;
}

void PutU16(std::vector<std::uint8_t>& v, int value)
{
    v.push_back(static_cast<std::uint8_t>(value & 0xFF));
    v.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

void PutPalette(std::vector<std::uint8_t>& v, const std::vector<Color>& palette)
{
    const std::size_t count = std::size_t(2) << PaletteBits(palette.size());
    for (std::size_t i = 0; i < count; ++i) {
        const Color c = i < palette.size() ? palette[i] : Color{0, 0, 0};
        v.push_back(c.r);
        v.push_back(c.g);
        v.push_back(c.b);
    }
}

void PutSubBlocks(std::vector<std::uint8_t>& v, const std::vector<std::uint8_t>& data)
{
    for (std::size_t i = 0; i < data.size(); i += 255) {
        const std::size_t n = std::min<std::size_t>(255, data.size() - i);
        v.push_back(static_cast<std::uint8_t>(n));
        v.insert(v.end(), data.begin() + static_cast<long>(i), data.begin() + static_cast<long>(i + n));
    }
    v.push_back(0);
}

std::vector<std::uint8_t> BuildGif(int width, int height, const std::vector<Color>& globalPalette,
                                   const std::vector<TestFrame>& frames, bool trailer = true)
{
    std::vector<std::uint8_t> v = {'G', 'I', 'F', '8', '9', 'a'};
    PutU16(v, width);
    PutU16(v, height);
    v.push_back(globalPalette.empty() ? 0x00 : static_cast<std::uint8_t>(0x80 | PaletteBits(globalPalette.size())));
    v.push_back(0); // fundo
    v.push_back(0); // proporção
    if (!globalPalette.empty()) PutPalette(v, globalPalette);

    // Extensão de aplicação (laço infinito), que o decodificador deve ignorar
    const std::vector<std::uint8_t> loop = {0x21, 0xFF, 11, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E',
                                            '2', '.', '0', 3, 1, 0, 0, 0};
    v.insert(v.end(), loop.begin(), loop.end());

    for (const TestFrame& f : frames) {
        if (f.control) {
            v.push_back(0x21);
            v.push_back(0xF9);
            v.push_back(4);
            v.push_back(static_cast<std::uint8_t>((f.disposal << 2) | (f.transparent >= 0 ? 1 : 0)));
            PutU16(v, f.delayCs);
            v.push_back(static_cast<std::uint8_t>(f.transparent >= 0 ? f.transparent : 0));
            v.push_back(0);
        }
        v.push_back(0x2C);
        PutU16(v, f.x);
        PutU16(v, f.y);
        PutU16(v, f.w);
        PutU16(v, f.h);
        std::uint8_t packed = f.interlaced ? 0x40 : 0x00;
        if (!f.localPalette.empty()) packed |= static_cast<std::uint8_t>(0x80 | PaletteBits(f.localPalette.size()));
        v.push_back(packed);
        if (!f.localPalette.empty()) PutPalette(v, f.localPalette);

        std::vector<std::uint8_t> stream = f.indices;
        if (f.interlaced) {
            stream.clear();
            const int start[] = {0, 4, 2, 1};
            const int step[] = {8, 8, 4, 2};
            for (int pass = 0; pass < 4; ++pass)
                for (int y = start[pass]; y < f.h; y += step[pass])
                    stream.insert(stream.end(), f.indices.begin() + y * f.w, f.indices.begin() + (y + 1) * f.w);
        }
        const std::size_t paletteSize = f.localPalette.empty() ? globalPalette.size() : f.localPalette.size();
        const int mcs = f.minCodeSize > 0 ? f.minCodeSize : std::max(2, PaletteBits(paletteSize) + 1);
        v.push_back(static_cast<std::uint8_t>(mcs));
        PutSubBlocks(v, LzwEncode(stream, mcs, f.clearWhenFull));
    }
    if (trailer) v.push_back(0x3B);
    return v;
}

bool Decode(const std::vector<std::uint8_t>& bytes, GifImage& image, std::string& error)
{
    return DecodeGif(bytes.data(), bytes.size(), image, error);
}

bool PixelIs(const GifImage& image, int frame, int x, int y, Color c, int alpha = 255)
{
    const std::uint8_t* p = image.Pixel(frame, x, y);
    if (!p) return false;
    if (alpha == 0) return p[3] == 0;
    return p[0] == c.r && p[1] == c.g && p[2] == c.b && p[3] == alpha;
}

const std::vector<Color> RGBW = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};

// ---------------------------------------------------------------------------

void TestDelays()
{
    CHECK(GifDelayMs(0) == 100);
    CHECK(GifDelayMs(1) == 100);
    CHECK(GifDelayMs(2) == 20);
    CHECK(GifDelayMs(10) == 100);
    CHECK(GifDelayMs(25) == 250);
}

void TestSingleFrame()
{
    TestFrame f;
    f.w = 4;
    f.h = 2;
    f.indices = {0, 1, 2, 3, 3, 2, 1, 0};
    GifImage image;
    std::string error;
    CHECK(Decode(BuildGif(4, 2, RGBW, {f}), image, error));
    CHECK(error.empty());
    CHECK(image.width == 4 && image.height == 2);
    CHECK(image.frames.size() == 1);
    CHECK(image.frames[0].rgba.size() == 4u * 2u * 4u);
    CHECK(image.frames[0].delayMs == 100);
    CHECK(PixelIs(image, 0, 0, 0, RGBW[0]));
    CHECK(PixelIs(image, 0, 3, 0, RGBW[3]));
    CHECK(PixelIs(image, 0, 0, 1, RGBW[3])); // y = 0 é a linha de cima
    CHECK(PixelIs(image, 0, 3, 1, RGBW[0]));
    CHECK(image.Pixel(0, 4, 0) == nullptr && image.Pixel(0, -1, 0) == nullptr);
    CHECK(image.Pixel(1, 0, 0) == nullptr && image.Pixel(-1, 0, 0) == nullptr);
}

void TestNoControlExtension()
{
    TestFrame f;
    f.w = f.h = 2;
    f.indices = {1, 1, 1, 1};
    f.control = false;
    GifImage image;
    std::string error;
    CHECK(Decode(BuildGif(2, 2, RGBW, {f}), image, error));
    CHECK(image.frames.size() == 1 && image.frames[0].delayMs == 100);
    CHECK(PixelIs(image, 0, 1, 1, RGBW[1]));
}

// Imagens aleatórias grandes e de cor única: exercita o crescimento do código
// até 12 bits, o caso KwKwK, a tabela cheia com e sem limpeza e paletas de
// 2 a 256 cores.
void TestLzwRoundTrip()
{
    std::mt19937 rng(1234);
    const int sizes[][2] = {{1, 1}, {3, 5}, {17, 13}, {64, 64}, {200, 150}, {300, 300}};
    const int paletteSizes[] = {2, 4, 16, 256};
    int cases = 0, mismatches = 0;
    for (int paletteSize : paletteSizes) {
        std::vector<Color> palette;
        for (int i = 0; i < paletteSize; ++i)
            palette.push_back({static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(255 - i),
                               static_cast<std::uint8_t>(i * 7)});
        for (const auto& s : sizes) {
            for (int pattern = 0; pattern < 3; ++pattern) {
                for (int clear = 0; clear < 2; ++clear) {
                    TestFrame f;
                    f.w = s[0];
                    f.h = s[1];
                    f.clearWhenFull = clear == 1;
                    std::uniform_int_distribution<int> any(0, paletteSize - 1);
                    for (int i = 0; i < f.w * f.h; ++i) {
                        int value = 0;
                        if (pattern == 0) value = any(rng);                   // ruído
                        else if (pattern == 1) value = 0;                     // cor única (KwKwK)
                        else value = (i / 7 + (i % 3 == 0 ? 1 : 0)) % paletteSize; // faixas
                        f.indices.push_back(static_cast<std::uint8_t>(value));
                    }
                    GifImage image;
                    std::string error;
                    ++cases;
                    if (!Decode(BuildGif(f.w, f.h, palette, {f}), image, error)) {
                        ++mismatches;
                        std::fprintf(stderr, "  falhou %dx%d paleta %d padrao %d: %s\n", f.w, f.h, paletteSize,
                                     pattern, error.c_str());
                        continue;
                    }
                    bool same = image.width == f.w && image.height == f.h && image.frames.size() == 1;
                    for (int i = 0; same && i < f.w * f.h; ++i)
                        same = PixelIs(image, 0, i % f.w, i / f.w, palette[f.indices[static_cast<std::size_t>(i)]]);
                    if (!same) ++mismatches;
                }
            }
        }
    }
    CHECK(cases == 4 * 6 * 3 * 2);
    CHECK(mismatches == 0);
}

void TestTransparencyAndDisposal()
{
    // Quadro 0: tudo vermelho. Quadro 1: só o pixel (1,1) verde, resto
    // transparente, descarte 2. Quadro 2: um pixel azul em (0,0), descarte 3.
    // Quadro 3: nada visível (só transparente).
    TestFrame red;
    red.w = red.h = 3;
    red.indices.assign(9, 0);
    red.disposal = 1;

    TestFrame green;
    green.w = green.h = 3;
    green.indices = {3, 3, 3, 3, 1, 3, 3, 3, 3};
    green.transparent = 3;
    green.disposal = 2;

    TestFrame blue;
    blue.x = 0;
    blue.y = 0;
    blue.w = blue.h = 1;
    blue.indices = {2};
    blue.disposal = 3;

    TestFrame none;
    none.w = none.h = 1;
    none.indices = {3};
    none.transparent = 3;

    GifImage image;
    std::string error;
    CHECK(Decode(BuildGif(3, 3, RGBW, {red, green, blue, none}), image, error));
    CHECK(image.frames.size() == 4);
    // Quadro 1: verde sobre o vermelho que ficou (descarte 1 do quadro 0)
    CHECK(PixelIs(image, 1, 1, 1, RGBW[1]));
    CHECK(PixelIs(image, 1, 0, 0, RGBW[0]));
    // Quadro 2: o quadro 1 foi descartado para transparente (área inteira 3x3)
    CHECK(PixelIs(image, 2, 0, 0, RGBW[2]));
    CHECK(PixelIs(image, 2, 1, 1, {}, 0));
    CHECK(PixelIs(image, 2, 2, 2, {}, 0));
    // Quadro 3: o azul (descarte 3) foi desfeito, volta ao estado anterior a ele
    CHECK(PixelIs(image, 3, 0, 0, {}, 0));
    CHECK(PixelIs(image, 3, 1, 1, {}, 0));
}

void TestOffsetClippingAndLocalPalette()
{
    TestFrame base;
    base.w = base.h = 4;
    base.indices.assign(16, 3);

    // Quadro deslocado que passa da borda direita/inferior, com paleta local
    TestFrame part;
    part.x = 2;
    part.y = 3;
    part.w = 3;
    part.h = 2;
    part.indices = {0, 1, 0, 1, 0, 1};
    part.localPalette = {{10, 20, 30}, {40, 50, 60}};

    GifImage image;
    std::string error;
    CHECK(Decode(BuildGif(4, 4, RGBW, {base, part}), image, error));
    CHECK(image.frames.size() == 2);
    CHECK(PixelIs(image, 1, 2, 3, {10, 20, 30}));
    CHECK(PixelIs(image, 1, 3, 3, {40, 50, 60}));
    CHECK(PixelIs(image, 1, 1, 3, RGBW[3]));
    CHECK(PixelIs(image, 1, 2, 2, RGBW[3]));
    CHECK(PixelIs(image, 0, 2, 3, RGBW[3])); // quadro 0 intocado
}

void TestInterlaced()
{
    TestFrame f;
    f.w = 2;
    f.h = 11; // passa por todas as quatro passadas
    f.interlaced = true;
    for (int y = 0; y < f.h; ++y)
        for (int x = 0; x < f.w; ++x) f.indices.push_back(static_cast<std::uint8_t>((y + x) % 4));
    GifImage image;
    std::string error;
    CHECK(Decode(BuildGif(2, 11, RGBW, {f}), image, error));
    bool same = image.frames.size() == 1;
    for (int y = 0; same && y < f.h; ++y)
        for (int x = 0; same && x < f.w; ++x) same = PixelIs(image, 0, x, y, RGBW[static_cast<std::size_t>((y + x) % 4)]);
    CHECK(same);
}

void TestFrameAt()
{
    GifImage image;
    CHECK(image.FrameAt(1.0) == 0); // sem quadros
    image.frames.resize(3);
    image.frames[0].delayMs = 100;
    image.frames[1].delayMs = 200;
    image.frames[2].delayMs = 100;
    CHECK(image.DurationMs() == 400);
    CHECK(image.FrameAt(0.0) == 0);
    CHECK(image.FrameAt(0.099) == 0);
    CHECK(image.FrameAt(0.1) == 1);
    CHECK(image.FrameAt(0.299) == 1);
    CHECK(image.FrameAt(0.3) == 2);
    CHECK(image.FrameAt(0.399) == 2);
    CHECK(image.FrameAt(0.4) == 0); // laço
    CHECK(image.FrameAt(4.15) == 1);
    CHECK(image.FrameAt(-3.0) == 0);
    CHECK(image.FrameAt(1e12) >= 0 && image.FrameAt(1e12) < 3);
    image.frames.resize(1);
    CHECK(image.FrameAt(123.0) == 0);
}

void TestErrors()
{
    GifImage image;
    image.width = 77; // `out` não pode mudar em caso de erro
    std::string error;

    CHECK(!DecodeGif(nullptr, 0, image, error) && !error.empty());
    const std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', 0, 0, 0, 0, 0, 0, 0, 0, 0};
    error.clear();
    CHECK(!Decode(png, image, error) && !error.empty());
    error.clear();
    CHECK(!Decode({'G', 'I', 'F', '9', '0', 'a', 1, 0, 1, 0, 0, 0, 0, 0x3B}, image, error) && !error.empty());

    TestFrame f;
    f.w = f.h = 2;
    f.indices = {0, 1, 2, 3};
    const std::vector<std::uint8_t> good = BuildGif(2, 2, RGBW, {f});

    // Qualquer truncamento antes do fim dos dados do quadro é erro, nunca crash
    int truncatedErrors = 0, truncatedCases = 0;
    for (std::size_t n = 0; n + 2 < good.size(); ++n) {
        std::vector<std::uint8_t> cut(good.begin(), good.begin() + static_cast<long>(n));
        ++truncatedCases;
        error.clear();
        if (!Decode(cut, image, error) && !error.empty()) ++truncatedErrors;
    }
    CHECK(truncatedErrors == truncatedCases);
    CHECK(image.width == 77);

    // Sem trailer, mas com o quadro completo: aceito
    GifImage noTrailer;
    error.clear();
    CHECK(Decode(BuildGif(2, 2, RGBW, {f}, false), noTrailer, error));
    CHECK(noTrailer.frames.size() == 1);

    // Sem quadros
    error.clear();
    CHECK(!Decode(BuildGif(2, 2, RGBW, {}), image, error) && !error.empty());

    // Sem tabela de cores alguma
    error.clear();
    CHECK(!Decode(BuildGif(2, 2, {}, {f}), image, error) && !error.empty());

    // Dimensões zero
    std::vector<std::uint8_t> zero = good;
    zero[6] = zero[7] = 0;
    error.clear();
    CHECK(!Decode(zero, image, error) && !error.empty());

    // Tamanho mínimo de código inválido
    TestFrame badCode = f;
    badCode.minCodeSize = 12;
    error.clear();
    CHECK(!Decode(BuildGif(2, 2, RGBW, {badCode}), image, error) && !error.empty());

    // Bloco desconhecido
    std::vector<std::uint8_t> junk = good;
    junk.insert(junk.end() - 1, 0x99);
    error.clear();
    CHECK(!Decode(junk, image, error) && !error.empty());

    // Código LZW fora da tabela: clear, literal, depois um código muito alto
    {
        BitWriter w;
        w.Write(4, 3); // clear (mcs 2)
        w.Write(1, 3);
        w.Write(7, 3); // próximo válido seria 6
        w.Write(5, 3);
        std::vector<std::uint8_t> v = {'G', 'I', 'F', '8', '9', 'a', 2, 0, 2, 0, 0x81, 0, 0};
        PutPalette(v, RGBW);
        v.insert(v.end(), {0x2C, 0, 0, 0, 0, 2, 0, 2, 0, 0, 2});
        PutSubBlocks(v, w.Finish());
        v.push_back(0x3B);
        error.clear();
        CHECK(!Decode(v, image, error) && !error.empty());
    }

    // Dados LZW curtos: os pixels que faltam ficam transparentes, sem erro
    {
        BitWriter w;
        w.Write(4, 3);
        w.Write(1, 3);
        w.Write(5, 3); // fim depois de um único pixel
        std::vector<std::uint8_t> v = {'G', 'I', 'F', '8', '9', 'a', 2, 0, 2, 0, 0x81, 0, 0};
        PutPalette(v, RGBW);
        v.insert(v.end(), {0x2C, 0, 0, 0, 0, 2, 0, 2, 0, 0, 2});
        PutSubBlocks(v, w.Finish());
        v.push_back(0x3B);
        GifImage shortImage;
        error.clear();
        CHECK(Decode(v, shortImage, error));
        CHECK(PixelIs(shortImage, 0, 0, 0, RGBW[1]));
        CHECK(PixelIs(shortImage, 0, 1, 0, {}, 0));
        CHECK(PixelIs(shortImage, 0, 1, 1, {}, 0));
    }

    error.clear();
    CHECK(!LoadGif("assets/nao_existe.gif", image, error) && error.find("nao_existe") != std::string::npos);
}

// Sprites do jogo: tamanho combinado (32x32 para ratos, hitbox de 24 no centro;
// 48x48 para o queijo), animados, com partes opacas e transparentes.
void CheckSprite(const std::string& path, int size)
{
    GifImage image;
    std::string error;
    const bool ok = LoadGif(path, image, error);
    CHECK(ok);
    if (!ok) {
        std::fprintf(stderr, "  %s\n", error.c_str());
        return;
    }
    CHECK(image.width == size && image.height == size);
    CHECK(!image.frames.empty());
    for (std::size_t f = 0; f < image.frames.size(); ++f) {
        int opaque = 0, transparent = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = 0; x < image.width; ++x) (image.Pixel(static_cast<int>(f), x, y)[3] ? opaque : transparent)++;
        CHECK(opaque > 0 && transparent > 0);
        CHECK(image.frames[f].delayMs > 0);
    }
}

void TestGameSprites()
{
    for (int i = 0; i < MAX_RATS; ++i) {
        const std::string name = RatSpriteName(i);
        CHECK(!name.empty() && name != "?");
        CheckSprite("assets/rats/" + name + ".gif", 32);
        for (int j = 0; j < i; ++j) CHECK(name != RatSpriteName(j)); // um sprite por rato
    }
    CHECK(std::string(RatSpriteName(-1)) == "?" && std::string(RatSpriteName(MAX_RATS)) == "?");
    CheckSprite("assets/CHEESE.gif", 48);
}

} // namespace

int main()
{
    TestDelays();
    TestSingleFrame();
    TestNoControlExtension();
    TestLzwRoundTrip();
    TestTransparencyAndDisposal();
    TestOffsetClippingAndLocalPalette();
    TestInterlaced();
    TestFrameAt();
    TestErrors();
    TestGameSprites();
    return TestSummary("GifTest");
}
