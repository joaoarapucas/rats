#pragma once

#include <cstdint>

#include <glad/glad.h>

// Textura 2D na GPU com bordas presas: sprites RGBA8 com filtro "nearest"
// (pixel art) ou o atlas de glifos (R8, linear com mipmaps).
// Todos os métodos que tocam OpenGL exigem um contexto ativo, inclusive o
// destrutor: a textura deve ser destruída antes da janela.
class Texture
{
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // Transfere a posse da textura; a origem fica vazia.
    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    // `rgba` tem width * height pixels com a linha de cima primeiro (como em
    // imagens); a textura é enviada invertida, para v = 0 ser a base.
    // Substitui a anterior (se houver). Retorna false se as dimensões forem inválidas.
    bool Create(int width, int height, const std::uint8_t* rgba);

    // Atlas de glifos: um canal (R8), linha 0 do bitmap em v = 0 (sem inverter),
    // filtro linear com mipmaps (texto nítido em qualquer tamanho).
    bool CreateGlyphAtlas(int width, int height, const std::uint8_t* coverage);

    void Bind(GLuint unit = 0) const;
    void Clear();

    bool IsValid() const { return id != 0; }
    int GetWidth() const { return width; }
    int GetHeight() const { return height; }

private:
    GLuint id = 0;
    int width = 0;
    int height = 0;
};
