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
const glm::vec3 GUARD_COLOR(0.95f, 0.30f, 0.25f);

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

std::string RaceLabel(const Season& season)
{
    return "CORRIDA " + std::to_string(std::min(season.RaceNumber(), season.TotalRaces())) + " DE " +
           std::to_string(season.TotalRaces());
}

std::string CapLabel(const Season& season)
{
    return season.BetCap() > 0 ? "TETO " + std::to_string(season.BetCap()) : "SEM TETO";
}

std::string MapLabel(const TileMap& map)
{
    std::string name = Upper(map.name.empty() ? std::string("SEM NOME") : map.name);
    if (map.difficulty == MapDifficulty::Simple) name += "  SIMPLES";
    else if (map.difficulty == MapDifficulty::Hard) name += "  DIFICIL";
    return name;
}

// Painel com título, duas linhas e barra de progresso (Preparing e Resolving)
void BuildProgress(std::vector<UiRect>& out, const glm::vec2& screen, float progress, const std::string& title,
                   const std::string& line1, const std::string& line2)
{
    const float W = 124.0f, H = 35.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);
    c.TextCentered(title, W, 4, GOLD_COLOR);
    c.TextCentered(line1, W, 11, TEXT_COLOR);
    c.TextCentered(line2, W, 18, DIM_TEXT_COLOR);
    c.Box(6, 27, W - 12, 4, BAR_BACK_COLOR, UiTag::BarBack);
    c.Box(6, 27, (W - 12) * std::clamp(progress, 0.0f, 1.0f), 4, GOLD_COLOR, UiTag::BarFill);
}

// O jogador só vê a categoria de velocidade, a não ser que tenha comprado o dossiê
std::string SpeedText(const Game& game, int rat)
{
    const RosterRat& r = game.GetSeason().GetRoster()[static_cast<std::size_t>(rat)];
    if (game.GetBackstage().Revealed(rat))
        return "VEL " + std::to_string(static_cast<int>(std::lround(r.EffectiveSpeed() * 100.0f)));
    return SpeedLabel(r.EffectiveSpeed());
}

float SpeedBar(const Game& game, int rat)
{
    const RosterRat& r = game.GetSeason().GetRoster()[static_cast<std::size_t>(rat)];
    if (game.GetBackstage().Revealed(rat))
        return std::clamp((r.EffectiveSpeed() - ROSTER_SPEED_MIN) / (ROSTER_SPEED_MAX - ROSTER_SPEED_MIN), 0.04f, 1.0f);
    const std::string label = SpeedLabel(r.EffectiveSpeed());
    return label == "LENTO" ? 0.25f : (label == "MEDIO" ? 0.55f : 0.9f);
}

// Marcadores: patrocinado (dourado) e guarda conhecida (vermelho)
void RatMarkers(Canvas& c, const Game& game, int rat, float x, float y)
{
    if (game.GetSeason().GetRoster()[static_cast<std::size_t>(rat)].sponsored) c.Box(x, y + 1, 3, 3, GOLD_COLOR, UiTag::Marker);
    if (game.GetBackstage().KnownGuarded(rat)) c.Box(x + 4, y + 1, 3, 3, GUARD_COLOR, UiTag::Marker);
}

std::string MenuLabel(const Game& game, const MenuEntry& entry)
{
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).name;
    case MenuKind::Sponsor: return "PATROCINAR";
    case MenuKind::Train: return "TREINAR";
    case MenuKind::Loan: return game.GetSeason().Debt() > 0 ? "PAGAR AGIOTA" : "AGIOTA";
    case MenuKind::ToBetting: return "IR PARA APOSTA >";
    }
    return "";
}

std::string MenuEffect(const Game& game, const MenuEntry& entry)
{
    const SeasonConfig& cfg = game.GetSeason().GetConfig();
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).effect;
    case MenuKind::Sponsor: return "RENDE " + std::to_string(cfg.sponsorPrize) + " A CADA VITORIA DELE";
    case MenuKind::Train: return "+4% VEL ATE O FIM. SO PATROCINADO";
    case MenuKind::Loan:
        if (game.GetSeason().Debt() > 0) return "QUITA A DIVIDA DE " + std::to_string(game.GetSeason().Debt());
        return "EMPRESTA " + std::to_string(game.GetSeason().LoanAmount()) + " A 15% POR CORRIDA";
    case MenuKind::ToBetting: return "ESCOLHER RATO E VALOR";
    }
    return "";
}

void BuildBackstage(std::vector<UiRect>& out, const glm::vec2& screen, const Game& game)
{
    const RacePlan* plan = game.GetPlan();
    if (!plan) return;
    const Season& season = game.GetSeason();
    const int n = game.GetBaseConfig().ratCount;
    const auto& menu = BackstageMenu();

    const float W = 230.0f, rowsTop = 12.0f, ratStep = 9.0f, menuStep = 7.0f;
    const float leftW = 118.0f, menuX = 123.0f;
    const float detailY = rowsTop + static_cast<float>(n) * ratStep + 1.0f;
    const float footerY = std::max(detailY + 16.0f, rowsTop + static_cast<float>(menu.size()) * menuStep + 3.0f);
    const float H = footerY + 30.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);

    const std::string header = RaceLabel(season) + "   " + MapLabel(game.GetMap()) + "   " + CapLabel(season);
    if (game.WasRefilled()) c.TextCentered("FALIU  SALDO RECARREGADO", W, 3, LOSE_COLOR);
    else c.TextCentered(header, W, 3, TEXT_COLOR);

    // Ratos
    for (int i = 0; i < n; ++i) {
        const float y = rowsTop + static_cast<float>(i) * ratStep;
        const bool selected = i == game.GetSelected();
        if (selected) {
            c.Box(2, y - 1, leftW, 7, HIGHLIGHT_COLOR, UiTag::Highlight);
            c.Text(">", 3, y, GOLD_COLOR, hud::TextAlign::Left, UiTag::Cursor);
        }
        c.Box(8, y, 5, 5, RatColor(i), UiTag::Swatch);
        const glm::vec3 text = selected ? TEXT_COLOR : DIM_TEXT_COLOR;
        c.Text(Upper(RatColorName(i)), 15, y, text);
        c.Text(SpeedText(game, i), 50, y, text);
        c.Text(SizeLabel(season.GetRoster()[static_cast<std::size_t>(i)].size), 81, y, text);
        RatMarkers(c, game, i, 87, y);
        c.Text(FormatOdd(plan->odds.odds[static_cast<std::size_t>(i)]), leftW, y, GOLD_COLOR, hud::TextAlign::Right);
    }

    // Detalhes do rato selecionado
    const int sel = game.GetSelected();
    const RosterRat& rat = season.GetRoster()[static_cast<std::size_t>(sel)];
    c.Text("VITORIAS " + std::to_string(rat.wins) + " EM " + std::to_string(rat.races), 4, detailY, TEXT_COLOR);
    if (game.GetBackstage().Revealed(sel)) {
        c.Text("DES " + std::to_string(rat.clumsy) + " FAR " + std::to_string(rat.nose) + " GUARDA " +
                   (game.GetBackstage().IsHouseGuarded(sel) ? "SIM" : "NAO"),
               4, detailY + 7, GOLD_COLOR);
    } else {
        c.Text("SEM DOSSIE", 4, detailY + 7, DIM_TEXT_COLOR);
    }

    // Menu
    for (std::size_t j = 0; j < menu.size(); ++j) {
        const int row = static_cast<int>(j);
        const float y = rowsTop + static_cast<float>(j) * menuStep;
        const bool current = row == game.GetMenuRow();
        if (current) {
            c.Box(menuX - 1, y - 1, W - menuX - 1, 7, HIGHLIGHT_COLOR, UiTag::Highlight);
            c.Text(">", menuX, y, GOLD_COLOR, hud::TextAlign::Left, UiTag::Cursor);
        }
        const bool blocked = !game.MenuBlockReason(row).empty();
        glm::vec3 color = blocked ? DIM_TEXT_COLOR : TEXT_COLOR;
        if (menu[j].kind == MenuKind::ToBetting) color = GOLD_COLOR;
        c.Text(MenuLabel(game, menu[j]), menuX + 6, y, color);
        const int cost = game.MenuCost(row);
        if (cost > 0) c.Text(std::to_string(cost), W - 4, y, blocked ? DIM_TEXT_COLOR : GOLD_COLOR, hud::TextAlign::Right);
    }

    // Rodapé: efeito do item, retorno da última ação, saldo e teclas
    const MenuEntry& entry = menu[static_cast<std::size_t>(game.GetMenuRow())];
    c.TextCentered(MenuEffect(game, entry), W, footerY, TEXT_COLOR);
    const std::string reason = game.MenuBlockReason(game.GetMenuRow());
    if (!game.GetMessage().empty()) {
        const bool bad = game.GetMessage().find("FLAGRADO") == 0;
        c.TextCentered(game.GetMessage(), W, footerY + 7, bad ? LOSE_COLOR : WIN_COLOR);
    } else if (!reason.empty()) {
        c.TextCentered(reason, W, footerY + 7, LOSE_COLOR);
    }
    c.Text("SALDO " + std::to_string(game.GetWallet().balance), 4, footerY + 16, TEXT_COLOR);
    if (season.Debt() > 0) c.TextCentered("DIVIDA " + std::to_string(season.Debt()), W, footerY + 16, LOSE_COLOR);
    c.Text("ACOES " + std::to_string(game.GetBackstage().ActionsUsed()) + " DE " +
               std::to_string(game.GetBackstage().MaxActions()),
           W - 4, footerY + 16, TEXT_COLOR, hud::TextAlign::Right);
    c.TextCentered("CIMA BAIXO ITEM   ESQ DIR RATO   ENTER USA", W, footerY + 23, DIM_TEXT_COLOR);
}

void BuildBetting(std::vector<UiRect>& out, const glm::vec2& screen, const Game& game)
{
    const RacePlan* plan = game.GetPlan();
    if (!plan) return;
    const int n = game.GetBaseConfig().ratCount;

    const Season& season = game.GetSeason();

    const float W = 140.0f;
    const float rowsTop = 12.0f, rowStep = 8.0f;
    const float footerY = rowsTop + static_cast<float>(n) * rowStep + 2.0f;
    const float H = footerY + 8.0f + 7.0f + 7.0f + 5.0f + 3.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);

    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);
    c.TextCentered("APOSTA  " + RaceLabel(season) + "  " + CapLabel(season), W, 3, TEXT_COLOR);

    for (int i = 0; i < n; ++i) {
        const float y = rowsTop + static_cast<float>(i) * rowStep;
        const bool selected = i == game.GetSelected();
        if (selected) {
            c.Box(2, y - 1, W - 4, 7, HIGHLIGHT_COLOR, UiTag::Highlight);
            c.Text(">", 4, y, GOLD_COLOR, hud::TextAlign::Left, UiTag::Cursor);
        }
        c.Box(9, y, 5, 5, RatColor(i), UiTag::Swatch);

        c.Box(17, y + 1, 20, 3, BAR_BACK_COLOR, UiTag::BarBack);
        c.Box(17, y + 1, 20.0f * SpeedBar(game, i), 3, BAR_FILL_COLOR, UiTag::BarFill);
        const glm::vec3 text = selected ? TEXT_COLOR : DIM_TEXT_COLOR;
        c.Text(SpeedText(game, i), 41, y, text);
        c.Text(SizeLabel(season.GetRoster()[static_cast<std::size_t>(i)].size), 74, y, text);
        RatMarkers(c, game, i, 80, y);
        c.Text("ODD " + FormatOdd(plan->odds.odds[static_cast<std::size_t>(i)]), W - 4, y, GOLD_COLOR,
               hud::TextAlign::Right);
    }

    c.Text("SALDO " + std::to_string(game.GetWallet().balance), 4, footerY, TEXT_COLOR);
    c.Text("APOSTA " + std::to_string(game.GetStake()), W - 4, footerY, GOLD_COLOR, hud::TextAlign::Right);
    if (game.GetWallet().balance <= 0) c.TextCentered("SEM SALDO: SO ASSISTINDO", W, footerY + 7, LOSE_COLOR);
    c.TextCentered("SETAS ESCOLHEM E MUDAM O VALOR", W, footerY + 15, DIM_TEXT_COLOR);
    c.TextCentered("ENTER APOSTA   TAB BASTIDORES", W, footerY + 22, DIM_TEXT_COLOR);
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
    const std::vector<std::string>& news = game.GetNews();
    const std::size_t lines = std::min<std::size_t>(news.size(), 6);
    const float newsY = 27.0f;
    const float footY = newsY + static_cast<float>(lines) * 7.0f + (lines > 0 ? 3.0f : 0.0f);
    const float W = 130.0f, H = footY + 9.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);

    const std::string winnerText = "VENCEU " + Upper(RatColorName(bet.winner));
    const float lineWidth = 5.0f + 3.0f + static_cast<float>(hud::TextWidth(winnerText));
    const float x0 = (W - lineWidth) * 0.5f;
    c.Box(x0, 3, 5, 5, RatColor(bet.winner), UiTag::Swatch);
    c.Text(winnerText, x0 + 8, 3, TEXT_COLOR);

    if (bet.payout > 0) c.TextCentered("VOCE GANHOU " + std::to_string(bet.payout), W, 11, WIN_COLOR);
    else if (bet.stake > 0) c.TextCentered("VOCE PERDEU " + std::to_string(bet.stake), W, 11, LOSE_COLOR);
    else c.TextCentered("SEM APOSTA", W, 11, DIM_TEXT_COLOR);
    c.TextCentered("SALDO " + std::to_string(game.GetWallet().balance), W, 19, TEXT_COLOR);
    for (std::size_t i = 0; i < lines; ++i)
        c.TextCentered(news[i], W, newsY + static_cast<float>(i) * 7.0f, GOLD_COLOR);
    c.TextCentered(game.GetSeason().IsOver() ? "ENTER VER PLACAR" : "ENTER PROXIMA CORRIDA", W, footY, DIM_TEXT_COLOR);
}

void BuildSeasonOver(std::vector<UiRect>& out, const glm::vec2& screen, const Game& game)
{
    const Season& season = game.GetSeason();
    const float W = 120.0f, H = 74.0f;
    const float px = PanelPixelSize(screen, W, H);
    Canvas c(out, CenteredTopLeft(screen, W, H, px), px);
    c.Box(0, 0, W, H, PANEL_COLOR, UiTag::Panel);
    c.TextCentered("FIM DA TEMPORADA", W, 4, GOLD_COLOR);
    const int start = season.GetConfig().startingBalance;
    const int score = season.Score();
    c.TextCentered("PLACAR " + std::to_string(score), W, 14, score >= start ? WIN_COLOR : LOSE_COLOR);
    c.Text("SALDO", 8, 25, DIM_TEXT_COLOR);
    c.Text(std::to_string(game.GetWallet().balance), W - 8, 25, TEXT_COLOR, hud::TextAlign::Right);
    c.Text("DIVIDA", 8, 32, DIM_TEXT_COLOR);
    c.Text(std::to_string(season.Debt()), W - 8, 32, season.Debt() > 0 ? LOSE_COLOR : TEXT_COLOR, hud::TextAlign::Right);
    c.Text("MAIOR GANHO", 8, 39, DIM_TEXT_COLOR);
    c.Text(std::to_string(season.BiggestWin()), W - 8, 39, TEXT_COLOR, hud::TextAlign::Right);
    c.Text("MAIOR PERDA", 8, 46, DIM_TEXT_COLOR);
    c.Text(std::to_string(season.BiggestLoss()), W - 8, 46, TEXT_COLOR, hud::TextAlign::Right);
    c.Text("PATROCINIOS", 8, 53, DIM_TEXT_COLOR);
    c.Text(std::to_string(season.SponsorIncome()), W - 8, 53, TEXT_COLOR, hud::TextAlign::Right);
    if (season.WentBroke()) c.TextCentered("FALIU NA TEMPORADA", W, 60, LOSE_COLOR);
    c.TextCentered("ENTER NOVA TEMPORADA", W, 67, DIM_TEXT_COLOR);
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
        BuildProgress(out, screen, planProgress, RaceLabel(game.GetSeason()), MapLabel(game.GetMap()), "CALCULANDO ODDS");
        break;
    case GamePhase::Backstage:
        BuildBackstage(out, screen, game);
        break;
    case GamePhase::Betting:
        BuildBetting(out, screen, game);
        break;
    case GamePhase::Resolving:
        BuildProgress(out, screen, planProgress, "PREPARANDO A PISTA", MapLabel(game.GetMap()), "OS CAPANGAS ESTAO AGINDO");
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
    case GamePhase::SeasonOver:
        BuildSeasonOver(out, screen, game);
        break;
    }
    return out;
}
