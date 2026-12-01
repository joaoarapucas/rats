#include "PostFx.h"

#include <algorithm>
#include <cstdio>

PostFx::~PostFx()
{
    DestroyTargets();
    if (emptyVao) glDeleteVertexArrays(1, &emptyVao);
}

bool PostFx::Initialize(const std::string& shaderDir)
{
    const std::string vert = shaderDir + "/fullscreen.vert";
    auto load = [&](Shader& s, const char* frag) {
        return s.CreateFromFile(vert.c_str(), (shaderDir + "/" + frag).c_str());
    };
    if (!load(background, "background.frag") || !load(extract, "bloom_extract.frag") || !load(blur, "blur.frag") ||
        !load(composite, "composite.frag") || !load(transition, "transition.frag"))
        return false;
    // Core profile: desenhar exige um VAO ligado, mesmo sem atributos
    if (!emptyVao) glGenVertexArrays(1, &emptyVao);
    return true;
}

bool PostFx::CreateTarget(Target& t, int w, int h, GLenum internalFormat, bool withDepth)
{
    DestroyTarget(t);
    t.width = std::max(1, w);
    t.height = std::max(1, h);
    glGenTextures(1, &t.color);
    glBindTexture(GL_TEXTURE_2D, t.color);
    const GLenum type = internalFormat == GL_RGBA16F ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE;
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), t.width, t.height, 0, GL_RGBA, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.color, 0);
    if (withDepth) {
        glGenRenderbuffers(1, &t.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, t.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, t.width, t.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        std::fprintf(stderr, "PostFx: framebuffer %dx%d incompleto\n", t.width, t.height);
        DestroyTarget(t);
    }
    return complete;
}

void PostFx::DestroyTarget(Target& t)
{
    if (t.depth) glDeleteRenderbuffers(1, &t.depth);
    if (t.color) glDeleteTextures(1, &t.color);
    if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
    t = Target{};
}

void PostFx::DestroyTargets()
{
    for (Target* t : {&scene, &halfA, &halfB, &quarterA, &quarterB, &final, &present, &snapshot}) DestroyTarget(*t);
    width = height = 0;
    hasSnapshot = false;
}

void PostFx::Resize(int w, int h)
{
    if (w <= 0 || h <= 0 || (w == width && h == height && scene.fbo)) return;
    DestroyTargets();
    bool ok = CreateTarget(scene, w, h, GL_RGBA16F, true);
    ok &= CreateTarget(halfA, w / 2, h / 2, GL_RGBA16F, false);
    ok &= CreateTarget(halfB, w / 2, h / 2, GL_RGBA16F, false);
    ok &= CreateTarget(quarterA, w / 4, h / 4, GL_RGBA16F, false);
    ok &= CreateTarget(quarterB, w / 4, h / 4, GL_RGBA16F, false);
    ok &= CreateTarget(final, w, h, GL_RGBA8, false);
    ok &= CreateTarget(present, w, h, GL_RGBA8, false);
    ok &= CreateTarget(snapshot, w, h, GL_RGBA8, false);
    if (!ok) {
        DestroyTargets();
        return;
    }
    width = w;
    height = h;
}

void PostFx::Fullscreen(const Target& target) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glViewport(0, 0, target.width, target.height);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void PostFx::BeginScene(const glm::vec3& clearColor)
{
    if (!Ready()) return;
    glBindFramebuffer(GL_FRAMEBUFFER, scene.fbo);
    glViewport(0, 0, width, height);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void PostFx::DrawBackground(int mode, float time, const glm::vec3& tint, float tintAmount)
{
    if (!Ready()) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    background.Use();
    background.SetInt("mode", mode);
    background.SetVec2("resolution", glm::vec2(width, height));
    background.SetFloat("time", time);
    background.SetVec3("tint", tint);
    background.SetFloat("tintAmount", tintAmount);
    Fullscreen(scene);
    glUseProgram(0);
}

void PostFx::EndScene(float time, float vignette)
{
    if (!Ready()) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glActiveTexture(GL_TEXTURE0);

    // Bloom: extrai o que passa do limiar em 1/2, desfoca, reduz para 1/4 e desfoca mais
    extract.Use();
    extract.SetInt("source", 0);
    extract.SetVec2("texel", glm::vec2(1.0f / static_cast<float>(scene.width), 1.0f / static_cast<float>(scene.height)));
    glBindTexture(GL_TEXTURE_2D, scene.color);
    Fullscreen(halfA);

    blur.Use();
    blur.SetInt("source", 0);
    auto blurPass = [&](Target& a, Target& b, int passes) {
        const glm::vec2 texel(1.0f / static_cast<float>(a.width), 1.0f / static_cast<float>(a.height));
        for (int i = 0; i < passes; ++i) {
            blur.SetVec2("direction", glm::vec2(texel.x, 0.0f));
            glBindTexture(GL_TEXTURE_2D, a.color);
            Fullscreen(b);
            blur.SetVec2("direction", glm::vec2(0.0f, texel.y));
            glBindTexture(GL_TEXTURE_2D, b.color);
            Fullscreen(a);
        }
    };
    blurPass(halfA, halfB, 1);
    // Reduz para 1/4 (o filtro linear faz a média) e desfoca de novo: halo largo
    blur.SetVec2("direction", glm::vec2(0.0f));
    glBindTexture(GL_TEXTURE_2D, halfA.color);
    Fullscreen(quarterA);
    blurPass(quarterA, quarterB, 2);

    composite.Use();
    composite.SetInt("scene", 0);
    composite.SetInt("bloomNear", 1);
    composite.SetInt("bloomFar", 2);
    composite.SetVec2("resolution", glm::vec2(width, height));
    composite.SetFloat("time", time);
    composite.SetFloat("vignette", vignette);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scene.color);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, halfA.color);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, quarterA.color);
    Fullscreen(final);
    for (GLenum unit : {GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0}) {
        glActiveTexture(unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glUseProgram(0);
}

void PostFx::CaptureSnapshot()
{
    if (!Ready()) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, present.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, snapshot.fbo);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    hasSnapshot = true;
}

void PostFx::Present(TransitionStyle style, float progress)
{
    if (!Ready()) return;
    if (!hasSnapshot) style = TransitionStyle::None; // primeiro quadro: nada para cobrir
    transition.Use();
    transition.SetInt("oldFrame", 0);
    transition.SetInt("newFrame", 1);
    transition.SetInt("style", style == TransitionStyle::Chips ? 1 : (style == TransitionStyle::Cards ? 2 : 0));
    transition.SetFloat("progress", progress);
    transition.SetVec2("resolution", glm::vec2(width, height));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, snapshot.color);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, final.color);
    Fullscreen(present);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, present.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
}

bool PostFx::ReadPresented(std::vector<std::uint8_t>& rgba) const
{
    if (!Ready()) return false;
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, present.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    // OpenGL lê de baixo para cima; a imagem vai de cima para baixo
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    rgba.resize(raw.size());
    for (int y = 0; y < height; ++y)
        std::copy_n(raw.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(height - 1 - y) * row), row,
                    rgba.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * row));
    for (std::size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
    return true;
}
