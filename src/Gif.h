#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Decodificador de GIF (87a/89a), sem OpenGL e sem dependências externas.
//
// Cada quadro é devolvido já composto sobre os anteriores, do tamanho da tela
// lógica do GIF, em RGBA8 com as linhas de cima para baixo. Suporta tabela de
// cores global e local, transparência, entrelaçamento e os métodos de descarte
// 0/1 (manter), 2 (restaurar para transparente) e 3 (restaurar o anterior).
// A cor de fundo do cabeçalho é ignorada: o fundo é sempre transparente, como
// nos navegadores.

struct GifFrame
{
    std::vector<std::uint8_t> rgba; // width * height * 4
    int delayMs = 100;
};

struct GifImage
{
    int width = 0;
    int height = 0;
    std::vector<GifFrame> frames;

    // Soma dos atrasos de todos os quadros.
    int DurationMs() const;
    // Quadro exibido no instante `seconds` de uma animação em laço (negativo
    // conta como 0). Retorna 0 se não houver quadros.
    int FrameAt(double seconds) const;
    // Pixel RGBA do quadro `frame` em (x, y), y = 0 na linha de cima.
    const std::uint8_t* Pixel(int frame, int x, int y) const;
};

// Atraso efetivo de um quadro: GIFs gravam centésimos de segundo e, como nos
// navegadores, atrasos de 0 ou 1 centésimo viram 100 ms.
int GifDelayMs(int centiseconds);

// Em caso de erro retorna false e preenche `error`; `out` só é alterado em caso
// de sucesso. Um GIF precisa ter ao menos um quadro.
bool DecodeGif(const std::uint8_t* data, std::size_t size, GifImage& out, std::string& error);
bool LoadGif(const std::string& path, GifImage& out, std::string& error);
