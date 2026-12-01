#pragma once

#include <glm/glm.hpp>

// Retângulo alinhado aos eixos, descrito pelo centro e pela metade do tamanho.
struct Rect
{
    glm::vec2 center{0.0f};
    glm::vec2 halfSize{0.0f};

    glm::vec2 Min() const { return center - halfSize; }
    glm::vec2 Max() const { return center + halfSize; }
};

// Mesmo centro, tamanho multiplicado por `factor`.
inline Rect Scaled(const Rect& r, float factor)
{
    return Rect{r.center, r.halfSize * factor};
}

// Maior quadrado centrado em `r` que cabe nele, com lado de no máximo `maxSide`.
inline Rect CenteredSquare(const Rect& r, float maxSide)
{
    const float half = glm::min(glm::min(r.halfSize.x, r.halfSize.y), maxSide * 0.5f);
    return Rect{r.center, glm::vec2(half)};
}

// Interseção estrita (encostar apenas na borda não conta).
inline bool Overlaps(const Rect& a, const Rect& b)
{
    glm::vec2 d = glm::abs(a.center - b.center);
    glm::vec2 s = a.halfSize + b.halfSize;
    return d.x < s.x && d.y < s.y;
}

// Área da interseção (0 se não houver).
inline float OverlapArea(const Rect& a, const Rect& b)
{
    glm::vec2 size = glm::max(glm::min(a.Max(), b.Max()) - glm::max(a.Min(), b.Min()), glm::vec2(0.0f));
    return size.x * size.y;
}
