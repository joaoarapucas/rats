#include "UiRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <glm/gtc/matrix_transform.hpp>

#include "Font.h"
#include "Sprites.h"
#include "WorldRenderer.h"

namespace {

// Sombra projetada do texto: deslocamento em frações da altura das maiúsculas
constexpr float SHADOW_OFFSET = 0.07f;
const glm::vec4 SHADOW_COLOR(0.0f, 0.0f, 0.0f, 0.75f);

// VAO com um quad de cantos por vértice (location 0) e um buffer de instâncias
// cujos atributos vec4 começam na location 1.
void CreateInstancedQuad(GLuint& vao, GLuint& corners, GLuint& instances, const float* cornerData,
                         std::size_t cornerBytes, int vec4PerInstance)
{
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &corners);
    glBindBuffer(GL_ARRAY_BUFFER, corners);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(cornerBytes), cornerData, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    glGenBuffers(1, &instances);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    const GLsizei stride = static_cast<GLsizei>(vec4PerInstance * 4 * sizeof(float));
    for (int i = 0; i < vec4PerInstance; ++i) {
        const GLuint location = static_cast<GLuint>(i + 1);
        glVertexAttribPointer(location, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<void*>(static_cast<std::size_t>(i) * 4 * sizeof(float)));
        glEnableVertexAttribArray(location);
        glVertexAttribDivisor(location, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void DeleteQuad(GLuint& vao, GLuint& corners, GLuint& instances)
{
    if (instances) glDeleteBuffers(1, &instances);
    if (corners) glDeleteBuffers(1, &corners);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = corners = instances = 0;
}

template <typename T>
void Upload(GLuint buffer, const std::vector<T>& data)
{
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    // Orfana o buffer a cada envio: o driver não espera o quadro anterior
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(T)), data.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

} // namespace

UiRenderer::~UiRenderer()
{
    Clear();
}

void UiRenderer::Clear()
{
    DeleteQuad(shapeVao, shapeCorners, shapeInstances);
    DeleteQuad(textVao, textCorners, textInstances);
    shapeShader.Clear();
    textShader.Clear();
    atlas.Clear();
    fonts = nullptr;
}

bool UiRenderer::Initialize(const std::string& shaderDir, const FontSet& fontSet)
{
    Clear();
    if (!fontSet.IsBaked()) return false;
    if (!shapeShader.CreateFromFile((shaderDir + "/ui.vert").c_str(), (shaderDir + "/ui.frag").c_str())) return false;
    if (!textShader.CreateFromFile((shaderDir + "/text.vert").c_str(), (shaderDir + "/text.frag").c_str()))
        return false;
    if (!atlas.CreateGlyphAtlas(fontSet.AtlasWidth(), fontSet.AtlasHeight(), fontSet.AtlasPixels().data()))
        return false;
    fonts = &fontSet;

    const float centered[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
    const float unit[] = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
    CreateInstancedQuad(shapeVao, shapeCorners, shapeInstances, centered, sizeof(centered), 5);
    CreateInstancedQuad(textVao, textCorners, textInstances, unit, sizeof(unit), 3);

    textShader.Use();
    textShader.SetInt("atlas", 1);
    glUseProgram(0);
    return true;
}

void UiRenderer::FlushShapes()
{
    if (shapes.empty()) return;
    Upload(shapeInstances, shapes);
    shapeShader.Use();
    shapeShader.SetMat4("projection", projection);
    glBindVertexArray(shapeVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(shapes.size()));
    glBindVertexArray(0);
    shapes.clear();
}

void UiRenderer::FlushGlyphs()
{
    if (glyphs.empty()) return;
    Upload(textInstances, glyphs);
    textShader.Use();
    textShader.SetMat4("projection", projection);
    atlas.Bind(1);
    glBindVertexArray(textVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(glyphs.size()));
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glyphs.clear();
}

void UiRenderer::AddText(const UiItem& item)
{
    std::vector<GlyphQuad> quads;
    fonts->Layout(item.text, item.role, item.capPx, item.origin, quads, item.scaleY);
    if (item.shadow) {
        const glm::vec2 offset(item.capPx * SHADOW_OFFSET, -item.capPx * SHADOW_OFFSET);
        const glm::vec4 color(glm::vec3(SHADOW_COLOR), SHADOW_COLOR.a * item.color.a);
        for (const GlyphQuad& q : quads)
            glyphs.push_back({glm::vec4(q.min + offset, q.max + offset), glm::vec4(q.uvMin, q.uvMax), color});
    }
    const glm::vec4 color(glm::vec3(item.color) * item.glow, item.color.a);
    for (const GlyphQuad& q : quads) glyphs.push_back({glm::vec4(q.min, q.max), glm::vec4(q.uvMin, q.uvMax), color});
}

void UiRenderer::Draw(const UiFrame& frame, std::size_t begin, std::size_t end, const glm::vec2& screen,
                      const RenderKit& kit, const GameSprites& sprites, double now)
{
    if (!fonts || screen.x <= 0.0f || screen.y <= 0.0f) return;
    end = std::min(end, frame.items.size());
    if (begin >= end) return;

    projection = glm::ortho(0.0f, screen.x, 0.0f, screen.y, -1.0f, 1.0f);
    const GLboolean culling = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    for (std::size_t i = begin; i < end; ++i) {
        const UiItem& item = frame.items[i];
        switch (item.kind) {
        case UiKind::Shape: {
            FlushGlyphs();
            int code = item.shape == UiShape::Box ? 0 : (item.shape == UiShape::Circle ? 1 : 2);
            if (item.gradient) code += 4;
            shapes.push_back({glm::vec4(item.rect.center, item.rect.halfSize), item.color, item.color2,
                              item.borderColor, glm::vec4(item.radius, item.border, static_cast<float>(code), item.glow)});
            break;
        }
        case UiKind::Text:
            FlushShapes();
            AddText(item);
            break;
        case UiKind::Sprite: {
            FlushShapes();
            FlushGlyphs();
            const AnimatedSprite* sprite = nullptr;
            if (item.sprite == UiSprite::Cheese) sprite = &sprites.cheese;
            else if (item.spriteIndex >= 0 && item.spriteIndex < MAX_RATS) sprite = &sprites.rats[item.spriteIndex];
            const Texture* texture = sprite ? sprite->FrameAt(now + 0.137 * item.spriteIndex) : nullptr;
            if (texture) DrawSpriteRect(kit, projection, item.rect, *texture, glm::vec3(item.color), item.color.a);
            break;
        }
        case UiKind::ClipBegin: {
            FlushShapes();
            FlushGlyphs();
            const glm::vec2 lo = glm::floor(item.rect.Min()), hi = glm::ceil(item.rect.Max());
            glEnable(GL_SCISSOR_TEST);
            glScissor(static_cast<GLint>(lo.x), static_cast<GLint>(lo.y), static_cast<GLsizei>(hi.x - lo.x),
                      static_cast<GLsizei>(hi.y - lo.y));
            break;
        }
        case UiKind::ClipEnd:
            FlushShapes();
            FlushGlyphs();
            glDisable(GL_SCISSOR_TEST);
            break;
        }
    }
    FlushShapes();
    FlushGlyphs();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glUseProgram(0);
    if (culling) glEnable(GL_CULL_FACE);
}
