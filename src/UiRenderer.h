#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "Shader.h"
#include "Texture.h"
#include "Ui.h"

class FontSet;
struct GameSprites;
struct RenderKit;

// Desenha a lista da interface (UiFrame): formas por SDF com instancing (uma
// draw call por sequência de formas), texto pelo atlas de glifos (uma draw
// call por sequência de textos), sprites com o shader básico e recortes com
// scissor. Exige contexto OpenGL ativo (inclusive no destrutor).
class UiRenderer
{
public:
    UiRenderer() = default;
    ~UiRenderer();
    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;

    // `fonts` precisa ter o atlas montado (FontSet::BakeAtlas) e viver mais que o renderer.
    bool Initialize(const std::string& shaderDir, const FontSet& fonts);

    // Desenha os itens [begin, end) em pixels de tela. Liga o blending e desliga
    // depth test e culling; restaura o culling.
    void Draw(const UiFrame& frame, std::size_t begin, std::size_t end, const glm::vec2& screen, const RenderKit& kit,
              const GameSprites& sprites, double now);

private:
    struct ShapeInstance
    {
        glm::vec4 rect;
        glm::vec4 fill;
        glm::vec4 fill2;
        glm::vec4 border;
        glm::vec4 params;
    };
    struct GlyphInstance
    {
        glm::vec4 rect;
        glm::vec4 uv;
        glm::vec4 color;
    };

    void Clear();
    void FlushShapes();
    void FlushGlyphs();
    void AddText(const UiItem& item);

    Shader shapeShader, textShader;
    GLuint shapeVao = 0, shapeCorners = 0, shapeInstances = 0;
    GLuint textVao = 0, textCorners = 0, textInstances = 0;
    Texture atlas;
    const FontSet* fonts = nullptr;
    glm::mat4 projection{1.0f};
    std::vector<ShapeInstance> shapes;
    std::vector<GlyphInstance> glyphs;
};
