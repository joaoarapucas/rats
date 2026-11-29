#include "Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "HudText.h"

namespace {

const glm::vec3 PANEL_COLOR(0.05f, 0.05f, 0.06f);
const glm::vec3 HIGHLIGHT_COLOR(0.17f, 0.17f, 0.21f);
const glm::vec3 TEXT_COLOR(0.95f, 0.95f, 0.95f);
const glm::vec3 DIM_TEXT_COLOR(0.55f, 0.55f, 0.60f);
const glm::vec3 GOLD_COLOR(1.00f, 0.85f, 0.10f);
const glm::vec3 WIN_COLOR(0.35f, 0.90f, 0.35f);
const glm::vec3 LOSE_COLOR(0.95f, 0.30f, 0.25f);
const glm::vec3 BAR_BACK_COLOR(0.20f, 0.20f, 0.23f);
const glm::vec3 BAR_FILL_COLOR(0.40f, 0.80f, 0.45f);

// Desenha em "unidades" (pixels da fonte) a partir de um canto superior esquerdo
// em pixels de tela; y das unidades cresce para baixo.
class Canvas
{
public:
    Canvas(std::vector<UiRect>& out, const glm::vec2& topLeft, float px) : out(out), topLeft(topLeft), px(px) {}

    void Box(float x, float y, float w, float h, const glm::vec3& color, UiTag tag)
    {
        if (w <= 0.0f || h <= 0.0f) return;
        glm::vec2 half(w * px * 0.5f, h * px * 0.5f);
        glm::vec2 center(topLeft.x + x * px + half.x, topLeft.y - y * px - half.y);
        out.push_back({{center, half}, color, tag});
    }

    void Text(const std::string& text, float x, float y, const glm::vec3& color,
              hud::TextAlign align = hud::TextAlign::Left, UiTag tag = UiTag::Text)
    {
        glm::vec2 anchor(topLeft.x + x * px, topLeft.y - y * px);
        for (const Rect& r : hud::LayoutText(text, anchor, px, align)) out.push_back({r, color, tag});
    }

    // Texto centralizado horizontalmente numa largura de `width` unidades
    void TextCentered(const std::string& text, float width, float y, const glm::vec3& color)
    {
        Text(text, (width - static_cast<float>(hud::TextWidth(text))) * 0.5f, y, color);
    }

private:
    std::vector<UiRect>& out;
    glm::vec2 topLeft;
    float px;
};

std::string Upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string FormatOdd(float odd)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", static_cast<double>(odd));
    return buffer;
}

// Pixel inteiro que faz um painel de w x h unidades caber na tela com folga
float PanelPixelSize(const glm::vec2& screen, float w, float h)
{
    float px = std::floor(std::min({std::round(screen.y / 150.0f), screen.x / (w + 8.0f), screen.y / (h + 8.0f)}));
    return std::max(1.0f, px);
}

// Canto superior esquerdo (em pixels inteiros) de um painel centralizado
glm::vec2 CenteredTopLeft(const glm::vec2& screen, float w, float h, float px)
{
    return {std::floor((screen.x - w * px) * 0.5f), std::floor((screen.y + h * px) * 0.5f)};
}

void BuildPreparing(std::vector<UiRect>& out, const glm::vec2& screen, float progress)
{
    const float W = 100.0f, H = 21.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);
    c.TextCentered("CALCULANDO ODDS", W, 4, TEXT_COLOR);
    c.Box(6, 13, W - 12, 4, BAR_BACK_COLOR, UiTag::BarBack);
    c.Box(6, 13, (W - 12) * std::clamp(progress, 0.0f, 1.0f), 4, GOLD_COLOR, UiTag::BarFill);
}

void BuildBetting(std::vector<UiRect>& out, const glm::vec2& screen, const Game& game)
{
    const RacePlan* plan = game.GetPlan();
    if (!plan) return;
    const int n = game.GetBaseConfig().ratCount;

    const float W = 124.0f;
    const float rowsTop = 12.0f, rowStep = 8.0f;
    const float footerY = rowsTop + static_cast<float>(n) * rowStep + 2.0f;
    const float H = footerY + 8.0f + 7.0f + 5.0f + 3.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);

    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);
    if (game.WasRefilled()) c.TextCentered("FALIU  SALDO RECARREGADO", W, 3, LOSE_COLOR);
    else c.TextCentered("ESCOLHA SEU RATO", W, 3, TEXT_COLOR);

    for (int i = 0; i < n; ++i) {
        const float y = rowsTop + static_cast<float>(i) * rowStep;
        const bool selected = i == game.GetSelected();
        if (selected) {
            c.Box(2, y - 1, W - 4, 7, HIGHLIGHT_COLOR, UiTag::Highlight);
            c.Text(">", 4, y, GOLD_COLOR, hud::TextAlign::Left, UiTag::Cursor);
        }
        c.Box(9, y, 5, 5, RatColor(i), UiTag::Swatch);

        const float factor = plan->speedFactors[static_cast<std::size_t>(i)];
        c.Box(17, y + 1, 24, 3, BAR_BACK_COLOR, UiTag::BarBack);
        c.Box(17, y + 1, 24.0f * std::clamp((factor - 0.75f) / 0.5f, 0.04f, 1.0f), 3, BAR_FILL_COLOR,
              UiTag::BarFill);
        c.Text("VEL " + std::to_string(static_cast<int>(std::lround(factor * 100.0f))), 45, y,
               selected ? TEXT_COLOR : DIM_TEXT_COLOR);
        c.Text("ODD " + FormatOdd(plan->odds.odds[static_cast<std::size_t>(i)]), W - 4, y, GOLD_COLOR,
               hud::TextAlign::Right);
    }

    c.Text("SALDO " + std::to_string(game.GetWallet().balance), 4, footerY, TEXT_COLOR);
    c.Text("APOSTA " + std::to_string(game.GetStake()), W - 4, footerY, GOLD_COLOR, hud::TextAlign::Right);
    c.TextCentered("SETAS ESCOLHEM E MUDAM O VALOR", W, footerY + 8, DIM_TEXT_COLOR);
    c.TextCentered("ENTER APOSTA   R NOVOS STATS", W, footerY + 15, DIM_TEXT_COLOR);
}

void BuildTimer(std::vector<UiRect>& out, const glm::vec2& screen, const Race& race, float px)
{
    const float margin = 3.0f * px;
    const std::string text = hud::FormatTimer(race.GetElapsed());
    const float w = static_cast<float>(hud::TextWidth(text)) + 4.0f, h = hud::GLYPH_HEIGHT + 4.0f;
    Canvas c(out, {screen.x - margin - w * px, screen.y - margin}, px);
    c.Box(0, 0, w, h, PANEL_COLOR, UiTag::Timer);
    glm::vec3 color = TEXT_COLOR;
    if (race.GetPhase() == RacePhase::Finished) color = RatColor(race.GetWinner());
    c.Text(text, 2, 2, color, hud::TextAlign::Left, UiTag::Timer);
}

void BuildBetBadge(std::vector<UiRect>& out, const glm::vec2& screen, const BetRecord& bet, float px)
{
    const float margin = 3.0f * px;
    const std::string text = "APOSTA " + std::to_string(bet.stake) + " x" + FormatOdd(bet.odd);
    const float w = 2.0f + 5.0f + 2.0f + static_cast<float>(hud::TextWidth(text)) + 2.0f, h = 9.0f;
    Canvas c(out, {margin, screen.y - margin}, px);
    c.Box(0, 0, w, h, PANEL_COLOR, UiTag::Panel);
    c.Box(2, 2, 5, 5, RatColor(bet.rat), UiTag::Swatch);
    c.Text(text, 9, 2, GOLD_COLOR);
}

void BuildResult(std::vector<UiRect>& out, const glm::vec2& screen, const Game& game)
{
    const BetRecord& bet = game.GetBet();
    const float W = 110.0f, H = 36.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);

    const std::string winnerText = "VENCEU " + Upper(RatColorName(bet.winner));
    const float lineWidth = 5.0f + 3.0f + static_cast<float>(hud::TextWidth(winnerText));
    const float x0 = (W - lineWidth) * 0.5f;
    c.Box(x0, 3, 5, 5, RatColor(bet.winner), UiTag::Swatch);
    c.Text(winnerText, x0 + 8, 3, TEXT_COLOR);

    if (bet.payout > 0) c.TextCentered("VOCE GANHOU " + std::to_string(bet.payout), W, 11, WIN_COLOR);
    else c.TextCentered("VOCE PERDEU " + std::to_string(bet.stake), W, 11, LOSE_COLOR);
    c.TextCentered("SALDO " + std::to_string(game.GetWallet().balance), W, 19, TEXT_COLOR);
    c.TextCentered("ENTER PROXIMA CORRIDA", W, 28, DIM_TEXT_COLOR);
}

} // namespace

float HudPixelSize(const glm::vec2& screen)
{
    // Pela altura (mínimo 2), mas limitado pela largura: selo da aposta (~80
    // unidades) + cronômetro (~36) + margens precisam caber lado a lado.
    constexpr float HUD_UNITS_WIDE = 130.0f;
    const float byHeight = std::max(2.0f, std::round(screen.y / 160.0f));
    return std::max(1.0f, std::min(byHeight, std::floor(screen.x / HUD_UNITS_WIDE)));
}

std::vector<UiRect> BuildScreenUi(const Game& game, const glm::vec2& screen, float planProgress)
{
    std::vector<UiRect> out;
    if (screen.x <= 0.0f || screen.y <= 0.0f) return out; // janela minimizada

    const float hudPx = HudPixelSize(screen);
    switch (game.GetPhase()) {
    case GamePhase::Preparing:
        BuildPreparing(out, screen, planProgress);
        break;
    case GamePhase::Betting:
        BuildBetting(out, screen, game);
        break;
    case GamePhase::Racing:
        BuildBetBadge(out, screen, game.GetBet(), hudPx);
        if (game.GetRace()) BuildTimer(out, screen, *game.GetRace(), hudPx);
        break;
    case GamePhase::Result:
        BuildBetBadge(out, screen, game.GetBet(), hudPx);
        if (game.GetRace()) BuildTimer(out, screen, *game.GetRace(), hudPx);
        BuildResult(out, screen, game);
        break;
    }
    return out;
}
