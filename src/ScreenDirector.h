#pragma once

#include "Game.h"

// Telas do jogo e transições entre elas (só a camada visual; o Game não sabe
// que isto existe). Sem OpenGL.
//
// Mesa: feltro, painéis e o mapa 2D em miniatura (cadastro, odds, bastidores,
// aposta, preparação da pista, fim de temporada). Arena: o mapa em tela cheia
// (corrida e resultado).
//
// O diretor mantém a "fase exibida", que pode atrasar a do Game: ao sair de
// uma fase de carregamento (Preparing, Resolving) ele segura a tela até o
// jackpot terminar de parar os rolos (no máximo MAX_HOLD segundos). Ao trocar a
// fase exibida inicia uma transição: chuva de fichas entre Mesa e Arena, um
// leque de cartas entre fases da Mesa; dentro da Arena (corrida -> resultado)
// a câmera de vitória já é a transição.

enum class Screen { Table, Arena };
enum class TransitionStyle { None, Chips, Cards };

Screen ScreenOf(GamePhase phase);
bool IsLoadingPhase(GamePhase phase);
TransitionStyle TransitionBetween(GamePhase from, GamePhase to);
float TransitionSeconds(TransitionStyle style);

class ScreenDirector
{
public:
    static constexpr float CHIPS_SECONDS = 1.4f;
    static constexpr float CARDS_SECONDS = 0.6f;
    static constexpr float MAX_HOLD = 3.0f;

    explicit ScreenDirector(GamePhase initial) : displayed(initial) {}

    // Uma vez por quadro, depois da lógica do jogo. `loadingSettled`: a animação
    // da fase de carregamento exibida terminou (ignorado nas outras fases).
    void Update(float dt, GamePhase actual, bool loadingSettled);

    GamePhase Displayed() const { return displayed; }
    Screen DisplayedScreen() const { return ScreenOf(displayed); }

    bool Holding() const { return holding; }
    bool Transitioning() const { return style != TransitionStyle::None; }
    TransitionStyle Style() const { return style; }
    // Avanço da transição em [0, 1] (0 fora de transição)
    float Progress() const;

    // Neste último Update a fase exibida mudou / uma transição começou (hora de
    // guardar a imagem da tela antiga).
    bool DisplayChanged() const { return changed; }
    bool TransitionStarted() const { return started; }

    // Entradas do jogador ficam suspensas enquanto a tela não acompanha o jogo.
    bool InputBlocked() const { return holding || Transitioning(); }

private:
    GamePhase displayed;
    TransitionStyle style = TransitionStyle::None;
    float elapsed = 0.0f;
    float held = 0.0f;
    bool holding = false;
    bool changed = false;
    bool started = false;
};
