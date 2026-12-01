#pragma once

#include <string>
#include <vector>

#include "Gif.h"
#include "Race.h"
#include "Texture.h"

// Sprite animado carregado de um GIF: um quadro por textura.
// Exige contexto OpenGL ativo (inclusive no destrutor).
class AnimatedSprite
{
public:
    // Substitui o sprite anterior. Em caso de erro fica vazio e preenche `error`.
    bool Load(const std::string& path, std::string& error);

    bool IsLoaded() const { return !frames.empty(); }
    int GetWidth() const { return timing.width; }
    int GetHeight() const { return timing.height; }
    int GetFrameCount() const { return static_cast<int>(frames.size()); }

    // Quadro exibido no instante `seconds` da animação em laço; nullptr se vazio.
    const Texture* FrameAt(double seconds) const;

private:
    GifImage timing; // só dimensões e atrasos (os pixels ficam na GPU)
    std::vector<Texture> frames;
};

// Sprites do jogo, lidos de `assetDir` (normalmente "assets"):
//   rats/<RatSpriteName(i)>.gif  um por rato
//   CHEESE.gif                   o objetivo
// Arquivos ausentes ou inválidos ficam vazios (o jogo desenha o quadrado no
// lugar) e cada problema vira uma linha em `errors`.
struct GameSprites
{
    AnimatedSprite rats[MAX_RATS];
    AnimatedSprite cheese;

    void Load(const std::string& assetDir, std::vector<std::string>& errors);
};
