#include "Gif.h"

#include <array>
#include <cmath>
#include <fstream>
#include <iterator>

namespace {

constexpr int LZW_MAX_CODES = 4096;
constexpr int LZW_MAX_BITS = 12;

// Leitura sequencial com verificação de limites.
class Reader
{
public:
    Reader(const std::uint8_t* data, std::size_t size) : data(data), size(size) {}

    bool AtEnd() const { return pos >= size; }
    bool Byte(std::uint8_t& out)
    {
        if (pos >= size) return false;
        out = data[pos++];
        return true;
    }
    bool U16(int& out)
    {
        if (size - pos < 2 || pos > size) return false;
        out = data[pos] | (data[pos + 1] << 8);
        pos += 2;
        return true;
    }
    bool Bytes(std::size_t count, const std::uint8_t*& out)
    {
        if (pos > size || size - pos < count) return false;
        out = data + pos;
        pos += count;
        return true;
    }

private:
    const std::uint8_t* data;
    std::size_t size;
    std::size_t pos = 0;
};

using Palette = std::vector<std::array<std::uint8_t, 3>>;

bool ReadPalette(Reader& in, int packedSizeBits, Palette& out)
{
    const std::size_t count = std::size_t(2) << packedSizeBits;
    const std::uint8_t* raw = nullptr;
    if (!in.Bytes(count * 3, raw)) return false;
    out.resize(count);
    for (std::size_t i = 0; i < count; ++i) out[i] = {raw[3 * i], raw[3 * i + 1], raw[3 * i + 2]};
    return true;
}

// Concatena uma sequência de sub-blocos (tamanho + dados) até o terminador 0.
bool ReadSubBlocks(Reader& in, std::vector<std::uint8_t>* out)
{
    for (;;) {
        std::uint8_t length = 0;
        if (!in.Byte(length)) return false;
        if (length == 0) return true;
        const std::uint8_t* raw = nullptr;
        if (!in.Bytes(length, raw)) return false;
        if (out) out->insert(out->end(), raw, raw + length);
    }
}

// Descompressão LZW de largura variável (bits do menos para o mais significativo).
// Produz no máximo `pixelCount` índices; dados a mais são ignorados e dados a
// menos deixam o restante sem desenhar.
bool DecodeLzw(const std::vector<std::uint8_t>& data, int minCodeSize, std::size_t pixelCount,
               std::vector<std::uint8_t>& out, std::string& error)
{
    out.clear();
    out.reserve(pixelCount);
    if (minCodeSize < 2 || minCodeSize > 8) {
        error = "tamanho minimo de codigo LZW invalido (" + std::to_string(minCodeSize) + ")";
        return false;
    }

    std::array<std::uint16_t, LZW_MAX_CODES> prefix{};
    std::array<std::uint8_t, LZW_MAX_CODES> suffix{};
    std::array<std::uint8_t, LZW_MAX_CODES> first{};
    std::array<std::uint16_t, LZW_MAX_CODES> length{};
    std::array<std::uint8_t, LZW_MAX_CODES> scratch{};

    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;
    for (int i = 0; i < clearCode; ++i) {
        suffix[i] = first[i] = static_cast<std::uint8_t>(i);
        length[i] = 1;
    }

    int codeSize = minCodeSize + 1;
    int next = clearCode + 2;
    int prev = -1;
    std::uint32_t bits = 0;
    int bitCount = 0;
    std::size_t pos = 0;

    auto emit = [&](int code) {
        const int n = length[code];
        int c = code;
        for (int i = n - 1; i >= 0; --i) {
            scratch[i] = suffix[c];
            c = prefix[c];
        }
        for (int i = 0; i < n && out.size() < pixelCount; ++i) out.push_back(scratch[i]);
    };

    while (out.size() < pixelCount) {
        while (bitCount < codeSize && pos < data.size()) {
            bits |= static_cast<std::uint32_t>(data[pos++]) << bitCount;
            bitCount += 8;
        }
        if (bitCount < codeSize) break; // dados acabaram sem código de fim
        const int code = static_cast<int>(bits & ((1u << codeSize) - 1));
        bits >>= codeSize;
        bitCount -= codeSize;

        if (code == clearCode) {
            codeSize = minCodeSize + 1;
            next = clearCode + 2;
            prev = -1;
            continue;
        }
        if (code == endCode) break;

        if (prev < 0) {
            if (code >= clearCode) {
                error = "codigo LZW invalido apos limpeza";
                return false;
            }
            emit(code);
            prev = code;
            continue;
        }

        std::uint8_t head;
        if (code < next) {
            head = first[code];
        } else if (code == next && next < LZW_MAX_CODES) {
            head = first[prev]; // caso KwKwK: o código ainda não existe
        } else {
            error = "codigo LZW fora da tabela";
            return false;
        }
        if (next < LZW_MAX_CODES) {
            prefix[next] = static_cast<std::uint16_t>(prev);
            suffix[next] = head;
            first[next] = first[prev];
            length[next] = static_cast<std::uint16_t>(length[prev] + 1);
            ++next;
            if (next == (1 << codeSize) && codeSize < LZW_MAX_BITS) ++codeSize;
        }
        emit(code);
        prev = code;
    }
    return true;
}

// Ordem das linhas de uma imagem entrelaçada: passadas 0/8, 4/8, 2/4, 1/2.
std::vector<int> RowOrder(int height, bool interlaced)
{
    std::vector<int> rows;
    rows.reserve(static_cast<std::size_t>(height));
    if (!interlaced) {
        for (int y = 0; y < height; ++y) rows.push_back(y);
        return rows;
    }
    const int start[] = {0, 4, 2, 1};
    const int step[] = {8, 8, 4, 2};
    for (int pass = 0; pass < 4; ++pass)
        for (int y = start[pass]; y < height; y += step[pass]) rows.push_back(y);
    return rows;
}

struct GraphicControl
{
    int disposal = 0;
    int delayCs = 0;
    int transparent = -1;
};

} // namespace

int GifDelayMs(int centiseconds)
{
    return centiseconds <= 1 ? 100 : centiseconds * 10;
}

int GifImage::DurationMs() const
{
    int total = 0;
    for (const GifFrame& f : frames) total += f.delayMs;
    return total;
}

int GifImage::FrameAt(double seconds) const
{
    if (frames.size() <= 1) return 0;
    const int total = DurationMs();
    if (total <= 0 || !std::isfinite(seconds) || seconds <= 0.0) return 0;
    long long t = static_cast<long long>(seconds * 1000.0) % total;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        t -= frames[i].delayMs;
        if (t < 0) return static_cast<int>(i);
    }
    return static_cast<int>(frames.size()) - 1;
}

const std::uint8_t* GifImage::Pixel(int frame, int x, int y) const
{
    if (frame < 0 || frame >= static_cast<int>(frames.size()) || x < 0 || y < 0 || x >= width || y >= height)
        return nullptr;
    return frames[static_cast<std::size_t>(frame)].rgba.data() + (static_cast<std::size_t>(y) * width + x) * 4;
}

bool DecodeGif(const std::uint8_t* data, std::size_t size, GifImage& out, std::string& error)
{
    Reader in(data, size);
    const std::uint8_t* signature = nullptr;
    if (!in.Bytes(6, signature) || std::string(reinterpret_cast<const char*>(signature), 3) != "GIF") {
        error = "nao e um arquivo GIF";
        return false;
    }
    const std::string version(reinterpret_cast<const char*>(signature) + 3, 3);
    if (version != "87a" && version != "89a") {
        error = "versao de GIF desconhecida (" + version + ")";
        return false;
    }

    GifImage image;
    std::uint8_t packed = 0, background = 0, aspect = 0;
    if (!in.U16(image.width) || !in.U16(image.height) || !in.Byte(packed) || !in.Byte(background) ||
        !in.Byte(aspect)) {
        error = "cabecalho truncado";
        return false;
    }
    if (image.width <= 0 || image.height <= 0) {
        error = "dimensoes invalidas";
        return false;
    }
    Palette globalPalette;
    if ((packed & 0x80) && !ReadPalette(in, packed & 0x07, globalPalette)) {
        error = "tabela de cores global truncada";
        return false;
    }

    const std::size_t canvasBytes = static_cast<std::size_t>(image.width) * image.height * 4;
    std::vector<std::uint8_t> canvas(canvasBytes, 0);
    GraphicControl control;

    for (;;) {
        std::uint8_t introducer = 0;
        if (!in.Byte(introducer)) {
            if (!image.frames.empty()) break; // sem trailer: aceita o que já foi lido
            error = "arquivo truncado antes do primeiro quadro";
            return false;
        }
        if (introducer == 0x3B) break; // trailer

        if (introducer == 0x21) { // extensão
            std::uint8_t label = 0;
            if (!in.Byte(label)) {
                error = "extensao truncada";
                return false;
            }
            std::vector<std::uint8_t> body;
            if (!ReadSubBlocks(in, &body)) {
                error = "extensao truncada";
                return false;
            }
            if (label == 0xF9 && body.size() >= 4) {
                control.disposal = (body[0] >> 2) & 0x07;
                control.delayCs = body[1] | (body[2] << 8);
                control.transparent = (body[0] & 0x01) ? body[3] : -1;
            }
            continue;
        }

        if (introducer != 0x2C) {
            error = "bloco desconhecido (0x" + std::string(1, "0123456789ABCDEF"[introducer >> 4]) +
                    std::string(1, "0123456789ABCDEF"[introducer & 0x0F]) + ")";
            return false;
        }

        int left = 0, top = 0, frameWidth = 0, frameHeight = 0;
        std::uint8_t framePacked = 0;
        if (!in.U16(left) || !in.U16(top) || !in.U16(frameWidth) || !in.U16(frameHeight) || !in.Byte(framePacked)) {
            error = "descritor de imagem truncado";
            return false;
        }
        Palette localPalette;
        if ((framePacked & 0x80) && !ReadPalette(in, framePacked & 0x07, localPalette)) {
            error = "tabela de cores local truncada";
            return false;
        }
        const Palette& palette = (framePacked & 0x80) ? localPalette : globalPalette;
        if (palette.empty()) {
            error = "quadro sem tabela de cores";
            return false;
        }

        std::uint8_t minCodeSize = 0;
        std::vector<std::uint8_t> compressed;
        if (!in.Byte(minCodeSize) || !ReadSubBlocks(in, &compressed)) {
            error = "dados de imagem truncados";
            return false;
        }
        std::vector<std::uint8_t> indices;
        const std::size_t pixelCount = static_cast<std::size_t>(frameWidth) * frameHeight;
        if (!DecodeLzw(compressed, minCodeSize, pixelCount, indices, error)) return false;

        const std::vector<std::uint8_t> before = control.disposal == 3 ? canvas : std::vector<std::uint8_t>();
        const std::vector<int> rows = RowOrder(frameHeight, (framePacked & 0x40) != 0);
        for (std::size_t k = 0; k < indices.size(); ++k) {
            const int fx = static_cast<int>(k % static_cast<std::size_t>(frameWidth));
            const int fy = rows[k / static_cast<std::size_t>(frameWidth)];
            const int x = left + fx, y = top + fy;
            if (x >= image.width || y >= image.height) continue; // fora da tela lógica
            const int index = indices[k];
            // Transparente, ou índice além da tabela (indefinido na especificação)
            if (index == control.transparent || index >= static_cast<int>(palette.size())) continue;
            std::uint8_t* px = canvas.data() + (static_cast<std::size_t>(y) * image.width + x) * 4;
            px[0] = palette[index][0];
            px[1] = palette[index][1];
            px[2] = palette[index][2];
            px[3] = 255;
        }

        GifFrame frame;
        frame.rgba = canvas;
        frame.delayMs = GifDelayMs(control.delayCs);
        image.frames.push_back(std::move(frame));

        if (control.disposal == 2) {
            for (int fy = 0; fy < frameHeight && top + fy < image.height; ++fy)
                for (int fx = 0; fx < frameWidth && left + fx < image.width; ++fx) {
                    std::uint8_t* px =
                        canvas.data() + (static_cast<std::size_t>(top + fy) * image.width + left + fx) * 4;
                    px[0] = px[1] = px[2] = px[3] = 0;
                }
        } else if (control.disposal == 3) {
            canvas = before;
        }
        control = GraphicControl{};
    }

    if (image.frames.empty()) {
        error = "GIF sem quadros";
        return false;
    }
    out = std::move(image);
    return true;
}

bool LoadGif(const std::string& path, GifImage& out, std::string& error)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = path + ": nao foi possivel abrir";
        return false;
    }
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!DecodeGif(bytes.data(), bytes.size(), out, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}
