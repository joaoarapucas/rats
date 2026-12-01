#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Game.h"
#include "Geometry.h"
#include "Theme.h"

class FontSet;
class JackpotReels;

// Interface em pixels de tela (sem OpenGL, testável sem contexto).
// Origem no canto inferior esquerdo da janela, Y para cima. BuildScreenUi
// devolve uma lista de desenho: o renderer percorre os itens na ordem (os
// primeiros ficam atrás).

enum class UiTag {
    Panel,     // painel principal da tela (um por tela de mesa)
    Highlight, // linha selecionada
    Text,
    Swatch,    // ficha com a cor do rato
    Cursor,
    BarBack,
    BarFill,
    Timer,
    Marker,    // patrocinado / guarda conhecida
    Reel,      // janela de um rolo do jackpot
    Bulb,      // lâmpada de letreiro
    Frame,     // moldura (mapa, letreiro)
    Decor,     // ornamentos sem significado de jogo
};

enum class UiKind { Shape, Text, Sprite, ClipBegin, ClipEnd };
enum class UiShape { Box, Circle, Chip }; // Chip: ficha de cassino (borda com listras)
enum class UiSprite { Rat, Cheese };

struct UiItem
{
    UiKind kind = UiKind::Shape;
    UiTag tag = UiTag::Decor;
    // Shape/Sprite/Clip: a área. Text: caixa da linha de base até o topo das
    // maiúsculas, na largura medida.
    Rect rect;
    glm::vec4 color{1.0f};       // preenchimento / cor do texto / tinta do sprite
    glm::vec4 color2{0.0f};      // Shape: cor da base do degradê (com `gradient`)
    bool gradient = false;       // Shape: degradê vertical de color2 (base) a color (topo)
    glm::vec4 borderColor{0.0f}; // Shape
    float border = 0.0f;         // Shape: espessura da borda (pixels)
    float radius = 0.0f;         // Box: raio dos cantos (pixels)
    float glow = 1.0f;           // multiplicador de cor; > 1 acende no bloom
    UiShape shape = UiShape::Box;

    // Text
    std::string text;
    theme::FontRole role = theme::FontRole::Body;
    float capPx = 0.0f;          // altura das maiúsculas
    glm::vec2 origin{0.0f};      // início da linha de base
    float scaleY = 1.0f;         // achatamento vertical (rolos do jackpot)
    bool shadow = false;         // sombra projetada

    // Sprite
    UiSprite sprite = UiSprite::Rat;
    int spriteIndex = 0;
};

struct UiFrame
{
    std::vector<UiItem> items;
    // Telas da mesa: onde o mapa 2D é desenhado, e antes de qual item (o
    // mapa fica sobre a moldura e sob os marcadores dos ratos).
    std::optional<Rect> mapSlot;
    std::size_t mapLayer = 0;
};

struct UiContext
{
    glm::vec2 screen{0.0f};
    const FontSet* fonts = nullptr;      // obrigatório (métricas do texto)
    GamePhase phase = GamePhase::Lobby;  // fase exibida (pode atrasar a do Game)
    float time = 0.0f;                   // segundos, para animações
    float progress = 0.0f;               // Preparing/Resolving: fração do trabalho feito
    const JackpotReels* reels = nullptr; // Preparing/Resolving; nulo = rolos parados no 7
};

UiFrame BuildScreenUi(const Game& game, const UiContext& context);

// Tamanho de uma unidade do HUD (cronômetro, aposta) para a tela: segue a
// altura, mas encolhe em janelas estreitas para o selo e o cronômetro não se tocarem.
float HudPixelSize(const glm::vec2& screen);

// Área livre da tela (em pixels) onde a câmera deve pôr o rato vencedor durante o
// resultado: ao lado do painel (ou abaixo dele, em telas em pé) e longe do
// cronômetro, sem encostar em nada que BuildScreenUi desenha. Fora da fase
// Result, ou se não sobrar espaço, devolve um retângulo vazio (halfSize 0).
Rect VictoryFocusRect(const Game& game, const glm::vec2& screen);

// Brilho [0, 1] da lâmpada `index` de um letreiro no instante `time`: um
// "pega-pega" de luzes que percorre a fila (uma acesa a cada três).
float MarqueeBulb(float time, int index, float speed = 1.5f);
