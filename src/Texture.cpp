#include "Texture.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

Texture::~Texture()
{
    Clear();
}

Texture::Texture(Texture&& other) noexcept
    : id(std::exchange(other.id, 0)), width(std::exchange(other.width, 0)), height(std::exchange(other.height, 0))
{
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this != &other) {
        Clear();
        id = std::exchange(other.id, 0);
        width = std::exchange(other.width, 0);
        height = std::exchange(other.height, 0);
    }
    return *this;
}

bool Texture::Create(int newWidth, int newHeight, const std::uint8_t* rgba)
{
    Clear();
    if (newWidth <= 0 || newHeight <= 0 || !rgba) return false;

    const std::size_t rowBytes = static_cast<std::size_t>(newWidth) * 4;
    std::vector<std::uint8_t> flipped(rowBytes * static_cast<std::size_t>(newHeight));
    for (int y = 0; y < newHeight; ++y) {
        const std::uint8_t* src = rgba + static_cast<std::size_t>(newHeight - 1 - y) * rowBytes;
        std::copy(src, src + rowBytes, flipped.begin() + static_cast<std::ptrdiff_t>(y * rowBytes));
    }

    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, newWidth, newHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    width = newWidth;
    height = newHeight;
    return true;
}

bool Texture::CreateGlyphAtlas(int newWidth, int newHeight, const std::uint8_t* coverage)
{
    Clear();
    if (newWidth <= 0 || newHeight <= 0 || !coverage) return false;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, newWidth, newHeight, 0, GL_RED, GL_UNSIGNED_BYTE, coverage);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    width = newWidth;
    height = newHeight;
    return true;
}

void Texture::Bind(GLuint unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id);
}

void Texture::Clear()
{
    if (id != 0) {
        glDeleteTextures(1, &id);
        id = 0;
    }
    width = 0;
    height = 0;
}
