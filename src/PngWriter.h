#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Gravador de PNG mínimo, sem dependências: RGBA8 ou cinza 8 bits, deflate em
// blocos "stored" (sem compressão). Serve às capturas de tela do harness de
// verificação, não à distribuição de imagens.
namespace png {

// Codifica a imagem como PNG em memória. `pixels` tem width*height*channels
// bytes, linha 0 = topo. `channels` deve ser 1 (cinza) ou 4 (RGBA).
// Devolve vazio se as dimensões não baterem com o buffer.
std::vector<std::uint8_t> Encode(int width, int height, int channels, const std::vector<std::uint8_t>& pixels);

// Codifica e grava em disco. Devolve false se a codificação ou a escrita falhar.
bool Write(const std::string& path, int width, int height, int channels, const std::vector<std::uint8_t>& pixels);

// Somas de verificação usadas pelo formato (expostas para teste)
std::uint32_t Crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0);
std::uint32_t Adler32(const std::uint8_t* data, std::size_t size);

} // namespace png
