#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "ScreenDirector.h"
#include "Shader.h"

// Pós-processamento e composição de telas. Exige contexto OpenGL ativo
// (inclusive no destrutor).
//
// Por quadro:
//   BeginScene      -> a cena (fundo, mundo, interface, confete) vai para um
//                      framebuffer HDR (RGBA16F + profundidade)
//   DrawBackground  -> fundo procedural (feltro ou carpete)
//   EndScene        -> bloom (limiar 1.0 em 1/2 e 1/4 da resolução), vinheta,
//                      grão; resultado no framebuffer "final"
//   Present         -> transição (imagem guardada x final) no framebuffer de
//                      apresentação, copiado para a janela
// CaptureSnapshot guarda a última imagem apresentada (a tela antiga de uma
// transição); ReadPresented lê a imagem apresentada (capturas de tela).
class PostFx
{
public:
    PostFx() = default;
    ~PostFx();
    PostFx(const PostFx&) = delete;
    PostFx& operator=(const PostFx&) = delete;

    bool Initialize(const std::string& shaderDir);

    // Recria os alvos se o tamanho mudou. Tamanho zero (janela minimizada) é ignorado.
    void Resize(int width, int height);
    bool Ready() const { return width > 0 && height > 0 && scene.fbo != 0; }
    int Width() const { return width; }
    int Height() const { return height; }

    void BeginScene(const glm::vec3& clearColor);
    // mode 0 = feltro, 1 = carpete; `tint` mistura a cor do vencedor no carpete
    void DrawBackground(int mode, float time, const glm::vec3& tint, float tintAmount);
    void EndScene(float time, float vignette);
    void CaptureSnapshot();
    void Present(TransitionStyle style, float progress);

    // Pixels RGBA da imagem apresentada, linha de cima primeiro.
    bool ReadPresented(std::vector<std::uint8_t>& rgba) const;

private:
    struct Target
    {
        GLuint fbo = 0, color = 0, depth = 0;
        int width = 0, height = 0;
    };

    static bool CreateTarget(Target& t, int w, int h, GLenum internalFormat, bool withDepth);
    static void DestroyTarget(Target& t);
    void DestroyTargets();
    void Fullscreen(const Target& target) const;

    Shader background, extract, blur, composite, transition;
    GLuint emptyVao = 0;
    int width = 0, height = 0;
    Target scene, halfA, halfB, quarterA, quarterB, final, present, snapshot;
    bool hasSnapshot = false;
};
