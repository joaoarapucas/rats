#include "Ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "CameraRig.h"
#include "Font.h"
#include "HudText.h"
#include "Jackpot.h"

using theme::FontRole;

namespace {

constexpr float PI = 3.14159265f;

// Altura das maiúsculas do texto corrido, em unidades do painel
constexpr float TEXT = 5.0f;

glm::vec4 C(const glm::vec3& rgb, float a = 1.0f)
{
    return glm::vec4(rgb, a);
}

const glm::vec4 CLEAR(0.0f);
const glm::vec3 BULB_COLOR(1.0f, 0.82f, 0.52f);

enum class Align { Left, Right };

// ---------------------------------------------------------------------------
// Primitivas em pixels
// ---------------------------------------------------------------------------

UiItem& PushShape(UiFrame& out, const Rect& rect, UiShape shape, const glm::vec4& fill, UiTag tag)
{
    UiItem item;
    item.kind = UiKind::Shape;
    item.shape = shape;
    item.rect = rect;
    item.color = fill;
    item.tag = tag;
    out.items.push_back(item);
    return out.items.back();
}

Rect FromCorners(const glm::vec2& lo, const glm::vec2& hi)
{
    return Rect{(lo + hi) * 0.5f, (hi - lo) * 0.5f};
}

void PushClip(UiFrame& out, const Rect& rect, bool begin)
{
    UiItem item;
    item.kind = begin ? UiKind::ClipBegin : UiKind::ClipEnd;
    item.rect = rect;
    out.items.push_back(item);
}

void PushSprite(UiFrame& out, const Rect& rect, UiSprite sprite, int index, const glm::vec4& tint)
{
    UiItem item;
    item.kind = UiKind::Sprite;
    item.rect = rect;
    item.sprite = sprite;
    item.spriteIndex = index;
    item.color = tint;
    out.items.push_back(item);
}

// Texto com a linha de base em `baseline` (pixels). `x` é a ponta esquerda
// (Left) ou direita (Right).
void PushText(UiFrame& out, const FontSet& fonts, const std::string& text, float x, float baseline, float capPx,
              const glm::vec4& color, Align align, UiTag tag, FontRole role, float glow = 1.0f, bool shadow = false,
              float scaleY = 1.0f)
{
    if (text.empty() || capPx <= 0.0f) return;
    const float width = fonts.Measure(text, role, capPx);
    const float left = align == Align::Left ? x : x - width;
    UiItem item;
    item.kind = UiKind::Text;
    item.tag = tag;
    item.text = text;
    item.role = role;
    item.capPx = capPx;
    item.origin = {left, baseline};
    item.scaleY = scaleY;
    item.color = color;
    item.glow = glow;
    item.shadow = shadow;
    item.rect = FromCorners({left, baseline}, {left + width, baseline + capPx * scaleY});
    out.items.push_back(item);
}

// Fila de lâmpadas ao longo do contorno de `r` (no meio de uma faixa de
// espessura `band` por dentro da borda), espaçadas ~`spacing` pixels.
void PushBulbs(UiFrame& out, const Rect& r, float band, float spacing, float bulbRadius, float time, float speed,
               int indexOffset = 0)
{
    const glm::vec2 lo = r.Min() + glm::vec2(band * 0.5f), hi = r.Max() - glm::vec2(band * 0.5f);
    const glm::vec2 size = hi - lo;
    if (size.x <= 0.0f || size.y <= 0.0f || spacing <= 0.0f) return;
    const float perimeter = 2.0f * (size.x + size.y);
    const int count = std::max(4, static_cast<int>(perimeter / spacing));
    const float step = perimeter / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        // Caminha no sentido horário a partir do canto superior esquerdo
        float d = static_cast<float>(i) * step;
        glm::vec2 p;
        if (d < size.x) p = {lo.x + d, hi.y};
        else if ((d -= size.x) < size.y) p = {hi.x, hi.y - d};
        else if ((d -= size.y) < size.x) p = {hi.x - d, lo.y};
        else p = {lo.x, lo.y + (d - size.x)};
        const float level = MarqueeBulb(time, i + indexOffset, speed);
        UiItem& bulb = PushShape(out, Rect{p, glm::vec2(bulbRadius)}, UiShape::Circle,
                                 C(glm::mix(glm::vec3(0.30f, 0.20f, 0.10f), BULB_COLOR, level)), UiTag::Bulb);
        bulb.glow = 1.0f + (theme::GLOW_BULB - 1.0f) * level;
        bulb.borderColor = C(theme::DARK_GOLD);
        bulb.border = std::max(0.75f, bulbRadius * 0.18f);
    }
}

// ---------------------------------------------------------------------------
// Canvas: desenha em "unidades" a partir de um canto superior esquerdo em
// pixels de tela; y das unidades cresce para baixo.
// ---------------------------------------------------------------------------
class Canvas
{
public:
    Canvas(UiFrame& out, const FontSet& fonts, const glm::vec2& topLeft, float px)
        : out(out), fonts(fonts), topLeft(topLeft), px(px)
    {
    }

    float Px() const { return px; }
    UiFrame& Out() { return out; }
    const FontSet& Fonts() const { return fonts; }

    glm::vec2 Point(float x, float y) const { return {topLeft.x + x * px, topLeft.y - y * px}; }
    Rect Area(float x, float y, float w, float h) const
    {
        return FromCorners(Point(x, y + h), Point(x + w, y));
    }

    UiItem& Box(float x, float y, float w, float h, const glm::vec4& fill, UiTag tag, float radius = 0.0f)
    {
        UiItem& item = PushShape(out, Area(x, y, std::max(w, 0.0f), std::max(h, 0.0f)), UiShape::Box, fill, tag);
        item.radius = radius * px;
        return item;
    }

    UiItem& Circle(float cx, float cy, float r, const glm::vec4& fill, UiTag tag)
    {
        return PushShape(out, Rect{Point(cx, cy), glm::vec2(r * px)}, UiShape::Circle, fill, tag);
    }

    float Width(const std::string& text, FontRole role = FontRole::Body, float size = TEXT) const
    {
        return fonts.Measure(text, role, size * px) / px;
    }

    // `y` é o topo das maiúsculas; o texto ocupa [y, y + size]
    void Text(const std::string& text, float x, float y, const glm::vec3& color, Align align = Align::Left,
              UiTag tag = UiTag::Text, FontRole role = FontRole::Body, float size = TEXT, float glow = 1.0f,
              bool shadow = false)
    {
        const glm::vec2 p = Point(x, y + size);
        PushText(out, fonts, text, p.x, p.y, size * px, C(color), align, tag, role, glow, shadow);
    }

    void TextCentered(const std::string& text, float width, float y, const glm::vec3& color,
                      FontRole role = FontRole::Body, float size = TEXT, float glow = 1.0f, bool shadow = false)
    {
        Text(text, (width - Width(text, role, size)) * 0.5f, y, color, Align::Left, UiTag::Text, role, size, glow,
             shadow);
    }

    // Texto com cada dígito numa célula de largura fixa (cronômetro: não treme);
    // os outros caracteres ocupam a própria largura
    float MonoWidth(const std::string& text, FontRole role, float size) const
    {
        float w = 0.0f;
        for (char ch : text) w += CellWidth(ch, role, size);
        return w;
    }
    void MonoText(const std::string& text, float x, float y, const glm::vec3& color, UiTag tag, FontRole role,
                  float size, float glow)
    {
        for (char ch : text) {
            const std::string glyph(1, ch);
            const float cell = CellWidth(ch, role, size);
            Text(glyph, x + (cell - Width(glyph, role, size)) * 0.5f, y, color, Align::Left, tag, role, size, glow);
            x += cell;
        }
    }

private:
    float CellWidth(char ch, FontRole role, float size) const
    {
        if (ch >= '0' && ch <= '9') return Width("0", role, size) * 1.08f;
        return Width(std::string(1, ch), role, size) + 0.3f;
    }

    UiFrame& out;
    const FontSet& fonts;
    glm::vec2 topLeft;
    float px;
};

// ---------------------------------------------------------------------------
// Peças de estilo
// ---------------------------------------------------------------------------

// Painel principal: laca preta com degradê, friso dourado duplo
void PanelBox(Canvas& c, float x, float y, float w, float h, UiTag tag = UiTag::Panel)
{
    UiItem& panel = c.Box(x, y, w, h, C(theme::INK * 1.6f), tag, 3.0f);
    panel.color2 = C(theme::BLACK);
    panel.gradient = true;
    panel.borderColor = C(theme::GOLD);
    panel.border = std::max(1.0f, 0.55f * c.Px());
    panel.glow = 1.0f;
    UiItem& inner = c.Box(x + 1.4f, y + 1.4f, w - 2.8f, h - 2.8f, CLEAR, UiTag::Decor, 2.0f);
    inner.borderColor = C(theme::DARK_GOLD);
    inner.border = std::max(0.75f, 0.22f * c.Px());
}

// Faixa vermelha de título no topo de um painel
void HeaderBand(Canvas& c, float x, float y, float w, float h)
{
    UiItem& band = c.Box(x, y, w, h, C(theme::RED), UiTag::Decor, 1.6f);
    band.color2 = C(theme::DARK_RED);
    band.gradient = true;
    band.borderColor = C(theme::DARK_GOLD);
    band.border = std::max(0.75f, 0.2f * c.Px());
}

void HighlightRow(Canvas& c, float x, float y, float w, float h)
{
    UiItem& row = c.Box(x, y, w, h, C(theme::RED * 0.85f), UiTag::Highlight, 1.4f);
    row.color2 = C(theme::DARK_RED);
    row.gradient = true;
    row.borderColor = C(theme::GOLD);
    row.border = std::max(0.75f, 0.25f * c.Px());
}

// Ficha de cassino com a cor do rato e o próprio rato desenhado em cima
void RatChip(Canvas& c, float cx, float cy, float radius, int rat, bool sprite = true)
{
    UiItem& chip = c.Circle(cx, cy, radius, C(RatColor(rat)), UiTag::Swatch);
    chip.shape = UiShape::Chip;
    chip.borderColor = C(theme::IVORY);
    chip.border = std::max(1.0f, radius * c.Px() * 0.22f);
    if (sprite) {
        const glm::vec2 p = c.Point(cx, cy);
        const float half = radius * c.Px() * 0.95f;
        PushSprite(c.Out(), Rect{p, glm::vec2(half)}, UiSprite::Rat, rat, glm::vec4(1.0f));
    }
}

std::string Upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

std::string FormatOdd(float odd)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", static_cast<double>(odd));
    return buffer;
}

// Tela em pé: mapa em cima e painel embaixo; deitada: lado a lado
bool IsPortrait(const glm::vec2& screen)
{
    return screen.y > screen.x * 1.05f;
}

// Escala (pixels por unidade) que faz um painel de w x h unidades caber na área
float PanelPixelSize(const glm::vec2& screen, const Rect& area, float w, float h)
{
    const glm::vec2 size = area.halfSize * 2.0f;
    const float px = std::min({screen.y / 150.0f, size.x / (w + 8.0f), size.y / (h + 8.0f)});
    return std::max(0.5f, px);
}

// Canto superior esquerdo (em pixels inteiros) de um painel centralizado na área
glm::vec2 CenteredTopLeft(const Rect& area, float w, float h, float px)
{
    return {std::floor(area.center.x - w * px * 0.5f), std::floor(area.center.y + h * px * 0.5f)};
}

Rect ScreenArea(const glm::vec2& screen)
{
    return Rect{screen * 0.5f, screen * 0.5f};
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

std::string MapName(const TileMap& map)
{
    return Upper(map.name.empty() ? std::string("SEM NOME") : map.name);
}

std::string MapLabel(const TileMap& map)
{
    std::string name = MapName(map);
    if (map.difficulty == MapDifficulty::Simple) name += "  ·  SIMPLES";
    else if (map.difficulty == MapDifficulty::Hard) name += "  ·  DIFÍCIL";
    return name;
}

// ---------------------------------------------------------------------------
// Mesa: mapa 2D numa moldura com lâmpadas ao lado (ou acima) do painel
// ---------------------------------------------------------------------------

struct TableLayout
{
    Rect panelArea;
    Rect frame;  // moldura do mapa
    Rect slot;   // onde o mapa é desenhado
    float frameBand = 0.0f;
    float labelBaseline = 0.0f, labelCap = 0.0f;
};

TableLayout ComputeTableLayout(const glm::vec2& screen, float panelW, float panelH, const glm::vec2& world)
{
    TableLayout t;
    const float m = std::max(4.0f, std::round(std::min(screen.x, screen.y) * 0.025f));
    const float prefer = screen.y / 150.0f;
    const float aspect = world.y > 0.0f ? world.x / world.y : 1.0f;
    const bool portrait = IsPortrait(screen);

    // O painel fica com a escala que a outra dimensão permite; o mapa leva o
    // resto, entre um mínimo (para dar para planejar) e um máximo (para o painel
    // continuar legível)
    glm::vec2 mapLo, mapHi;
    if (!portrait) {
        const float px = std::min(prefer, (screen.y - 2.0f * m) / (panelH + 8.0f));
        float mapW = std::clamp(screen.x - 3.0f * m - (panelW + 8.0f) * px, 0.36f * screen.x, 0.6f * screen.x);
        // O mapa não precisa ser mais largo do que a altura permite
        const float availH = screen.y - 2.0f * m;
        mapW = std::min(mapW, availH * 0.86f * aspect + availH * 0.1f);
        mapLo = {m, m};
        mapHi = {m + mapW, screen.y - m};
        t.panelArea = FromCorners({mapHi.x + m, m}, {screen.x - m, screen.y - m});
    } else {
        const float px = std::min(prefer, (screen.x - 2.0f * m) / (panelW + 8.0f));
        float mapH = std::clamp(screen.y - 3.0f * m - (panelH + 8.0f) * px, 0.28f * screen.y, 0.5f * screen.y);
        const float availW = screen.x - 2.0f * m;
        mapH = std::min(mapH, availW * 0.86f / aspect + availW * 0.14f);
        mapLo = {m, screen.y - m - mapH};
        mapHi = {screen.x - m, screen.y - m};
        t.panelArea = FromCorners({m, m}, {screen.x - m, mapLo.y - m});
    }

    // Rótulo da pista logo acima da moldura; moldura e mapa centralizados no resto
    const glm::vec2 area = mapHi - mapLo;
    t.labelCap = std::clamp(std::min(area.y, area.x) * 0.045f, 7.0f, 34.0f);
    const float labelH = t.labelCap * 2.0f;
    const glm::vec2 avail = glm::max(area - glm::vec2(0.0f, labelH), glm::vec2(1.0f));
    t.frameBand = std::max(5.0f, 0.04f * std::min(avail.x, avail.y));
    const glm::vec2 inner = glm::max(avail - glm::vec2(2.0f * t.frameBand), glm::vec2(1.0f));
    glm::vec2 slotSize = inner;
    if (inner.x / inner.y > aspect) slotSize.x = inner.y * aspect;
    else slotSize.y = inner.x / aspect;
    const glm::vec2 center(mapLo.x + area.x * 0.5f, mapLo.y + avail.y * 0.5f);
    t.slot = Rect{glm::floor(center), glm::floor(slotSize * 0.5f)};
    t.frame = Rect{t.slot.center, t.slot.halfSize + glm::vec2(t.frameBand)};
    t.labelBaseline = t.frame.Max().y + t.labelCap * 0.7f;
    return t;
}

// Moldura, lâmpadas e (depois do mapa) o anel no rato selecionado
void BuildMapFrame(UiFrame& out, const FontSet& fonts, const Game& game, const TableLayout& t, float time,
                   int selectedRat)
{
    const float band = t.frameBand;
    UiItem& frame = PushShape(out, t.frame, UiShape::Box, C(theme::BLACK), UiTag::Frame);
    frame.color2 = C(theme::DARK_RED * 0.6f);
    frame.gradient = true;
    frame.radius = band * 0.7f;
    frame.borderColor = C(theme::GOLD);
    frame.border = std::max(1.0f, band * 0.14f);
    PushBulbs(out, t.frame, band, band * 1.7f, band * 0.26f, time, 1.5f);

    // Rótulo da pista acima da moldura
    const std::string label = "PISTA  ·  " + MapLabel(game.GetMap());
    const float width = fonts.Measure(label, FontRole::Display, t.labelCap);
    float cap = t.labelCap;
    if (width > t.frame.halfSize.x * 2.0f) cap *= t.frame.halfSize.x * 2.0f / width;
    PushText(out, fonts, label, t.frame.center.x - fonts.Measure(label, FontRole::Display, cap) * 0.5f,
             t.labelBaseline, cap, C(theme::GOLD), Align::Left, UiTag::Frame, FontRole::Display, theme::GLOW_SOFT, true);

    out.mapSlot = t.slot;
    out.mapLayer = out.items.size();

    // Friso por cima da borda do mapa
    UiItem& lip = PushShape(out, Rect{t.slot.center, t.slot.halfSize + glm::vec2(1.0f)}, UiShape::Box, CLEAR,
                            UiTag::Decor);
    lip.borderColor = C(theme::DARK_GOLD);
    lip.border = std::max(1.0f, band * 0.12f);

    // Anel pulsante no rato escolhido (posição da largada, antes da corrida)
    const Race* race = game.GetRace();
    if (!race || selectedRat < 0 || selectedRat >= static_cast<int>(race->GetRats().size())) return;
    const glm::vec2 world = game.GetMap().WorldSize();
    const glm::vec2 slotSize = t.slot.halfSize * 2.0f;
    const glm::vec4 b = ArenaBounds(world, slotSize.x / slotSize.y);
    const Rect body = race->GetRatRect(race->GetRats()[static_cast<std::size_t>(selectedRat)]);
    const glm::vec2 uv((body.center.x - b.x) / (b.y - b.x), (body.center.y - b.z) / (b.w - b.z));
    const glm::vec2 p = t.slot.Min() + uv * slotSize;
    const float scale = slotSize.x / (b.y - b.x);
    const float radius = std::max(6.0f, body.halfSize.x * scale * 1.9f) * (1.0f + 0.12f * std::sin(time * 6.0f));
    UiItem& ring = PushShape(out, Rect{p, glm::vec2(radius)}, UiShape::Circle, CLEAR, UiTag::Decor);
    ring.borderColor = C(theme::GOLD);
    ring.border = std::max(1.5f, radius * 0.16f);
    ring.glow = theme::GLOW_NEON;
}

// Monta a tela da mesa: decide a escala do painel na área que sobra ao lado do
// mapa e devolve o Canvas do painel
Canvas TablePanel(UiFrame& out, const FontSet& fonts, const Game& game, const glm::vec2& screen, float W, float H,
                  float time, int selectedRat)
{
    const TableLayout t = ComputeTableLayout(screen, W, H, game.GetMap().WorldSize());
    BuildMapFrame(out, fonts, game, t, time, selectedRat);
    const float px = PanelPixelSize(screen, t.panelArea, W, H);
    return Canvas(out, fonts, CenteredTopLeft(t.panelArea, W, H, px), px);
}

Canvas CenteredPanel(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, float W, float H)
{
    const Rect area = ScreenArea(screen);
    const float px = PanelPixelSize(screen, area, W, H);
    return Canvas(out, fonts, CenteredTopLeft(area, W, H, px), px);
}

// ---------------------------------------------------------------------------
// Jackpot (Preparing e Resolving)
// ---------------------------------------------------------------------------

// Um símbolo da fita do rolo, centrado em `center`, com `height` pixels de
// altura nominal, achatado por `squash` (perspectiva do cilindro e borrão)
void ReelSymbolItems(UiFrame& out, const FontSet& fonts, ReelSymbol symbol, int reel, const glm::vec2& center,
                     float height, float width, float squash, float light, float alpha, bool lit)
{
    const glm::vec3 shade(light);
    switch (symbol) {
    case ReelSymbol::Seven: {
        const float cap = height * 0.95f;
        const float w = fonts.Measure("7", FontRole::Display, cap);
        PushText(out, fonts, "7", center.x - w * 0.5f, center.y - cap * squash * 0.5f, cap,
                 C(theme::RED * shade * (lit ? 1.25f : 1.0f), alpha), Align::Left, UiTag::Decor, FontRole::Display,
                 lit ? theme::GLOW_NEON : 1.0f, false, squash);
        break;
    }
    case ReelSymbol::Bar: {
        const glm::vec2 half(width * 0.40f, height * 0.26f * squash);
        UiItem& bar = PushShape(out, Rect{center, half}, UiShape::Box, C(theme::BLACK, alpha), UiTag::Decor);
        bar.radius = half.y * 0.4f;
        bar.borderColor = C(theme::GOLD * shade, alpha);
        bar.border = std::max(1.0f, height * 0.05f);
        const float cap = height * 0.30f;
        const float w = fonts.Measure("BAR", FontRole::Display, cap);
        PushText(out, fonts, "BAR", center.x - w * 0.5f, center.y - cap * squash * 0.5f, cap,
                 C(theme::IVORY * shade, alpha), Align::Left, UiTag::Decor, FontRole::Display, 1.0f, false, squash);
        break;
    }
    case ReelSymbol::Dollar: {
        const float cap = height * 0.85f;
        const float w = fonts.Measure("$", FontRole::Body, cap);
        PushText(out, fonts, "$", center.x - w * 0.5f, center.y - cap * squash * 0.5f, cap,
                 C(theme::EMERALD * shade, alpha), Align::Left, UiTag::Decor, FontRole::Body, 1.0f, false, squash);
        break;
    }
    case ReelSymbol::Cheese:
    case ReelSymbol::Rat: {
        const glm::vec2 half(height * 0.5f, height * 0.5f * squash);
        if (symbol == ReelSymbol::Cheese)
            PushSprite(out, Rect{center, half}, UiSprite::Cheese, 0, glm::vec4(shade, alpha));
        else
            PushSprite(out, Rect{center, half}, UiSprite::Rat, (reel * 3 + 1) % MAX_RATS, glm::vec4(shade, alpha));
        break;
    }
    }
}

void BuildJackpot(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game,
                  const UiContext& ctx, const std::string& title, const std::string& line1, const std::string& line2)
{
    const float W = 130.0f, H = 72.0f;
    Canvas c = TablePanel(out, fonts, game, screen, W, H, ctx.time, -1);
    const float px = c.Px();
    PanelBox(c, 0, 0, W, H);
    c.TextCentered(title, W, 4, theme::GOLD, FontRole::Shadow, 6.0f, theme::GLOW_SOFT, true);

    const bool done = !ctx.reels || ctx.reels->Done();
    const float flash = done && ctx.reels ? std::max(0.0f, 1.0f - ctx.reels->SecondsSinceDone() * 1.5f) : 0.0f;

    // Gabinete do caça-níquel com letreiro de lâmpadas
    const float cabX = 9.0f, cabY = 14.0f, cabW = W - 18.0f, cabH = 38.0f;
    UiItem& cabinet = c.Box(cabX, cabY, cabW, cabH, C(theme::RED), UiTag::Frame, 3.0f);
    cabinet.color2 = C(theme::DARK_RED);
    cabinet.gradient = true;
    cabinet.borderColor = C(theme::GOLD);
    cabinet.border = std::max(1.0f, 0.6f * px);
    PushBulbs(out, c.Area(cabX, cabY, cabW, cabH), 2.4f * px, 4.2f * px, 0.62f * px, ctx.time,
              done ? 5.0f : 1.5f);
    c.TextCentered("JACKPOT", W, cabY + 3.4f, done ? theme::GOLD : theme::GOLD * 0.75f, FontRole::Marquee, 6.0f,
                   done ? theme::GLOW_NEON + flash : theme::GLOW_SOFT);

    // Rolos
    const float reelW = 26.0f, reelH = 21.0f, gap = 4.0f;
    const float reelsX = (W - (3.0f * reelW + 2.0f * gap)) * 0.5f, reelY = cabY + 13.0f;
    constexpr float SYMBOL_ANGLE = 0.74f; // radianos por símbolo no cilindro
    for (int r = 0; r < JackpotReels::REELS; ++r) {
        const float x = reelsX + static_cast<float>(r) * (reelW + gap);
        const Rect window = c.Area(x, reelY, reelW, reelH);
        UiItem& face = PushShape(out, window, UiShape::Box, C(theme::IVORY), UiTag::Reel);
        face.color2 = C(theme::IVORY * 0.78f);
        face.gradient = true;
        face.radius = 1.0f * px;
        face.borderColor = C(theme::DARK_GOLD);
        face.border = std::max(1.0f, 0.45f * px);

        PushClip(out, window, true);
        const float position = ctx.reels ? ctx.reels->Position(r) : 0.0f;
        const float speed = ctx.reels ? ctx.reels->Speed(r) : 0.0f;
        const float halfH = window.halfSize.y;
        const float radius = halfH / std::sin(SYMBOL_ANGLE * 1.25f);
        const float cell = radius * SYMBOL_ANGLE;
        const float base = std::floor(position);
        for (int k = -2; k <= 2; ++k) {
            const float index = base + static_cast<float>(k);
            const float angle = (index - position) * SYMBOL_ANGLE;
            if (std::abs(angle) >= PI * 0.5f) continue;
            const int symbol = ((static_cast<int>(index) % JackpotReels::SYMBOLS) + JackpotReels::SYMBOLS) %
                               JackpotReels::SYMBOLS;
            const glm::vec2 center(window.center.x, window.center.y + radius * std::sin(angle));
            const float squash = std::cos(angle) * (1.0f + 0.7f * speed);
            const float light = 0.35f + 0.65f * std::pow(std::cos(angle), 1.5f);
            const bool lit = done && k == 0 && symbol == static_cast<int>(ReelSymbol::Seven);
            ReelSymbolItems(out, fonts, static_cast<ReelSymbol>(symbol), r, center, cell * 0.62f,
                            window.halfSize.x * 2.0f, squash, light, 1.0f - 0.45f * speed, lit);
        }
        // Sombra do cilindro em cima e embaixo
        const float shadeH = halfH * 0.42f;
        UiItem& top = PushShape(out, FromCorners({window.Min().x, window.Max().y - shadeH}, window.Max()),
                                UiShape::Box, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f), UiTag::Decor);
        top.color2 = glm::vec4(0.0f);
        top.gradient = true;
        UiItem& bottom = PushShape(out, FromCorners(window.Min(), {window.Max().x, window.Min().y + shadeH}),
                                   UiShape::Box, glm::vec4(0.0f), UiTag::Decor);
        bottom.color2 = glm::vec4(0.0f, 0.0f, 0.0f, 0.55f);
        bottom.gradient = true;
        PushClip(out, window, false);
    }
    // Linha de pagamento
    UiItem& payline = c.Box(reelsX - 2.0f, reelY + reelH * 0.5f - 0.3f, 3.0f * reelW + 2.0f * gap + 4.0f, 0.6f,
                            C(theme::RED, 0.85f), UiTag::Decor);
    payline.glow = done ? theme::GLOW_NEON : 1.2f;

    c.TextCentered(line1, W, cabY + cabH + 4.0f, theme::IVORY);
    c.TextCentered(done ? "TUDO PRONTO!" : line2, W, cabY + cabH + 11.5f, done ? theme::WIN : theme::DIM_IVORY);
}

// ---------------------------------------------------------------------------
// Bastidores e aposta
// ---------------------------------------------------------------------------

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

// Marcadores: patrocinado (ficha dourada) e guarda conhecida (vermelha)
void RatMarkers(Canvas& c, const Game& game, int rat, float x, float y)
{
    if (game.GetSeason().IsSponsoredBy(game.GetCurrentPlayer(), rat)) {
        UiItem& m = c.Circle(x + 1.5f, y + 2.5f, 1.6f, C(theme::GOLD), UiTag::Marker);
        m.glow = theme::GLOW_SOFT;
    }
    if (game.GetBackstage().KnownGuarded(rat)) c.Circle(x + 5.5f, y + 2.5f, 1.6f, C(theme::LOSE), UiTag::Marker);
}

std::string MenuLabel(const Game& game, const MenuEntry& entry)
{
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).name;
    case MenuKind::Sponsor: return "PATROCINAR";
    case MenuKind::Train: return "TREINAR";
    case MenuKind::Loan: return game.GetSeason().Debt(game.GetCurrentPlayer()) > 0 ? "PAGAR AGIOTA" : "AGIOTA";
    case MenuKind::ToBetting: return "IR PARA A APOSTA  »";
    }
    return "";
}

std::string MenuEffect(const Game& game, const MenuEntry& entry)
{
    const SeasonConfig& cfg = game.GetSeason().GetConfig();
    switch (entry.kind) {
    case MenuKind::Action: return GetActionInfo(entry.action).effect;
    case MenuKind::Sponsor: return "RENDE " + std::to_string(cfg.sponsorPrize) + " A CADA VITÓRIA DELE";
    case MenuKind::Train: return "+4% VEL ATÉ O FIM. SÓ PATROCINADO";
    case MenuKind::Loan:
        if (const int debt = game.GetSeason().Debt(game.GetCurrentPlayer()); debt > 0)
            return "QUITA A DÍVIDA DE " + std::to_string(debt);
        return "EMPRESTA " + std::to_string(game.GetSeason().LoanAmount()) + " A 15% POR CORRIDA";
    case MenuKind::ToBetting: return "ESCOLHER RATO E VALOR";
    }
    return "";
}

// Com 2+ jogadores, bastidores e aposta ganham uma linha no topo com o nome da vez
float TurnLineHeight(const Game& game)
{
    return game.PlayerCount() > 1 ? 8.0f : 0.0f;
}

void TurnLine(Canvas& c, const Game& game, float W)
{
    if (game.PlayerCount() <= 1) return;
    c.TextCentered("VEZ DE " + game.GetPlayerName(game.GetCurrentPlayer()) + "  ·  " +
                       std::to_string(game.GetTurnIndex() + 1) + " DE " + std::to_string(game.PlayerCount()),
                   W, 3.5f, theme::GOLD, FontRole::Display, TEXT, theme::GLOW_SOFT);
}

void BuildBackstage(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float time)
{
    const RacePlan* plan = game.GetPlan();
    if (!plan) return;
    const Season& season = game.GetSeason();
    const int n = game.GetBaseConfig().ratCount;
    const auto& menu = BackstageMenu();

    const int player = game.GetCurrentPlayer();
    const float top = TurnLineHeight(game);
    const float rowsTop = 15.0f + top, ratStep = 9.0f, menuStep = 7.5f;
    // Tela deitada: uma coluna (ratos em cima, menu embaixo), estreita, para o
    // mapa ganhar largura. Tela em pé: duas colunas, baixa, para o mapa ganhar altura.
    const bool stacked = !IsPortrait(screen);

    // Colunas medidas com a fonte (independem do tamanho da tela: unidades)
    auto widest = [&](const std::vector<std::string>& texts, FontRole role) {
        float w = 0.0f;
        for (const std::string& t : texts) w = std::max(w, fonts.Measure(t, role, TEXT));
        return w;
    };
    std::vector<std::string> ratNames, speeds = {"LENTO", "MEDIO", "RAPIDO", "VEL 188"}, menuLabels, effects;
    for (int i = 0; i < MAX_RATS; ++i) ratNames.push_back(Upper(RatColorName(i)));
    for (const MenuEntry& e : menu) {
        menuLabels.push_back(MenuLabel(game, e));
        effects.push_back(MenuEffect(game, e));
    }
    menuLabels.push_back("PAGAR AGIOTA");
    const std::string helpItems = "CIMA/BAIXO ITEM   ·   ESQ/DIR RATO", helpUse = "ENTER USA";
    const std::string help = helpItems + "   ·   " + helpUse;
    const float nameX = 16.0f;
    const float speedX = nameX + widest(ratNames, FontRole::Body) + 3.0f;
    const float sizeX = speedX + widest(speeds, FontRole::Body) + 3.0f;
    const float markX = sizeX + widest({"P", "M", "G"}, FontRole::Body) + 2.0f;
    const float ratsW = markX + 9.0f + widest({"99.99"}, FontRole::Display) + 3.0f;
    const float menuW = 6.0f + widest(menuLabels, FontRole::Body) + 4.0f + widest({"999"}, FontRole::Display) + 5.0f;
    const float detailY = rowsTop + static_cast<float>(n) * ratStep + 1.0f;

    float W = 0.0f, leftW = 0.0f, menuX = 0.0f, menuTop = 0.0f, footerY = 0.0f, H = 0.0f;
    if (stacked) {
        W = std::max({ratsW + 2.0f, menuW + 4.0f, widest(effects, FontRole::Body) + 10.0f,
                      widest({helpItems}, FontRole::Body) + 10.0f, 120.0f});
        leftW = W - 2.0f;
        menuX = 4.0f;
        menuTop = detailY + 16.0f;
        footerY = menuTop + static_cast<float>(menu.size()) * menuStep + 3.0f;
        H = footerY + 37.0f;
    } else {
        leftW = ratsW;
        menuX = leftW + 5.0f;
        W = std::max(230.0f, menuX + menuW);
        menuTop = rowsTop;
        footerY = std::max(detailY + 16.0f, rowsTop + static_cast<float>(menu.size()) * menuStep + 3.0f);
        H = footerY + 30.0f;
    }
    Canvas c = TablePanel(out, fonts, game, screen, W, H, time, game.GetSelected());
    PanelBox(c, 0, 0, W, H);

    TurnLine(c, game, W);
    HeaderBand(c, 3, 2 + top, W - 6, 9);
    const std::string header = RaceLabel(season) + "   ·   BASTIDORES   ·   " + CapLabel(season);
    const std::string shortHeader = "BASTIDORES   ·   " + CapLabel(season);
    const std::string& title = c.Width(header, FontRole::Display) <= W - 10.0f ? header : shortHeader;
    if (game.WasRefilled()) c.TextCentered("FALIU  ·  SALDO RECARREGADO", W, 4 + top, theme::IVORY, FontRole::Display);
    else c.TextCentered(title, W, 4 + top, theme::GOLD, FontRole::Display, TEXT, theme::GLOW_SOFT);

    // Ratos
    for (int i = 0; i < n; ++i) {
        const float y = rowsTop + static_cast<float>(i) * ratStep;
        const bool selected = i == game.GetSelected();
        if (selected) {
            HighlightRow(c, 2, y - 1.5f, leftW - 2.0f, 8);
            c.Text("»", 3, y, theme::GOLD, Align::Left, UiTag::Cursor);
        }
        RatChip(c, 10.5f, y + 2.5f, 3.4f, i);
        const glm::vec3 text = selected ? theme::IVORY : theme::DIM_IVORY;
        c.Text(Upper(RatColorName(i)), nameX, y, text);
        c.Text(SpeedText(game, i), speedX, y, text);
        c.Text(SizeLabel(season.GetRoster()[static_cast<std::size_t>(i)].size), sizeX, y, text);
        RatMarkers(c, game, i, markX, y);
        c.Text(FormatOdd(plan->odds.odds[static_cast<std::size_t>(i)]), leftW - 3.0f, y, theme::GOLD, Align::Right,
               UiTag::Text, FontRole::Display, TEXT, theme::GLOW_SOFT);
    }

    // Detalhes do rato selecionado
    const int sel = game.GetSelected();
    const RosterRat& rat = season.GetRoster()[static_cast<std::size_t>(sel)];
    c.Text("VITÓRIAS " + std::to_string(rat.wins) + " EM " + std::to_string(rat.races), 4, detailY, theme::IVORY);
    if (game.GetBackstage().Revealed(sel)) {
        c.Text("DES " + std::to_string(rat.clumsy) + "  FAR " + std::to_string(rat.nose) + "  GUARDA " +
                   (game.GetBackstage().IsHouseGuarded(sel) ? "SIM" : "NÃO"),
               4, detailY + 7, theme::GOLD);
    } else {
        c.Text("SEM DOSSIÊ", 4, detailY + 7, theme::DIM_IVORY);
    }

    // Separador entre ratos e menu
    if (stacked) c.Box(4.0f, menuTop - 3.5f, W - 8.0f, 0.3f, C(theme::DARK_GOLD), UiTag::Decor);
    else c.Box(menuX - 3.0f, rowsTop - 1.0f, 0.3f, footerY - rowsTop - 2.0f, C(theme::DARK_GOLD), UiTag::Decor);

    // Menu
    for (std::size_t j = 0; j < menu.size(); ++j) {
        const int row = static_cast<int>(j);
        const float y = menuTop + static_cast<float>(j) * menuStep;
        const bool current = row == game.GetMenuRow();
        if (current) {
            HighlightRow(c, menuX - 2, y - 1.5f, W - menuX, 8);
            c.Text("»", menuX - 1, y, theme::GOLD, Align::Left, UiTag::Cursor);
        }
        const bool blocked = !game.MenuBlockReason(row).empty();
        glm::vec3 color = blocked ? theme::DIM_IVORY : theme::IVORY;
        if (menu[j].kind == MenuKind::ToBetting) color = theme::GOLD;
        c.Text(MenuLabel(game, menu[j]), menuX + 5, y, color);
        const int cost = game.MenuCost(row);
        if (cost > 0)
            c.Text(std::to_string(cost), W - 5, y, blocked ? theme::DIM_IVORY : theme::GOLD, Align::Right,
                   UiTag::Text, FontRole::Display);
    }

    // Rodapé: efeito do item, retorno da última ação, saldo e teclas
    const MenuEntry& entry = menu[static_cast<std::size_t>(game.GetMenuRow())];
    c.TextCentered(MenuEffect(game, entry), W, footerY, theme::IVORY);
    const std::string reason = game.MenuBlockReason(game.GetMenuRow());
    if (!game.GetMessage().empty()) {
        const bool bad = game.GetMessage().find("FLAGRADO") == 0;
        c.TextCentered(game.GetMessage(), W, footerY + 7, bad ? theme::LOSE : theme::WIN);
    } else if (!reason.empty()) {
        c.TextCentered(reason, W, footerY + 7, theme::LOSE);
    }
    c.Text("SALDO " + std::to_string(game.GetWallet().balance), 5, footerY + 15.5f, theme::GOLD, Align::Left,
           UiTag::Text, FontRole::Display, TEXT, theme::GLOW_SOFT);
    if (season.Debt(player) > 0)
        c.TextCentered("DÍVIDA " + std::to_string(season.Debt(player)), W, footerY + 15.5f, theme::LOSE,
                       FontRole::Display);
    c.Text("AÇÕES " + std::to_string(game.GetBackstage().ActionsUsed()) + " DE " +
               std::to_string(game.GetBackstage().MaxActions()),
           W - 5, footerY + 15.5f, theme::IVORY, Align::Right, UiTag::Text, FontRole::Display);
    if (stacked) {
        c.TextCentered(helpItems, W, footerY + 23, theme::DIM_IVORY);
        c.TextCentered(helpUse, W, footerY + 30, theme::DIM_IVORY);
    } else {
        c.TextCentered(help, W, footerY + 23, theme::DIM_IVORY);
    }
}

void BuildBetting(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float time)
{
    const RacePlan* plan = game.GetPlan();
    if (!plan) return;
    const int n = game.GetBaseConfig().ratCount;
    const Season& season = game.GetSeason();

    const float top = TurnLineHeight(game);
    const float W = 140.0f;
    const float rowsTop = 15.0f + top, rowStep = 9.0f;
    const float footerY = rowsTop + static_cast<float>(n) * rowStep + 2.0f;
    const float H = footerY + 32.0f;
    Canvas c = TablePanel(out, fonts, game, screen, W, H, time, game.GetSelected());
    PanelBox(c, 0, 0, W, H);
    TurnLine(c, game, W);
    HeaderBand(c, 3, 2 + top, W - 6, 9);
    c.TextCentered("APOSTAS  ·  " + RaceLabel(season) + "  ·  " + CapLabel(season), W, 4 + top, theme::GOLD,
                   FontRole::Display, TEXT, theme::GLOW_SOFT);

    for (int i = 0; i < n; ++i) {
        const float y = rowsTop + static_cast<float>(i) * rowStep;
        const bool selected = i == game.GetSelected();
        if (selected) {
            HighlightRow(c, 2, y - 1.5f, W - 4, 8);
            c.Text("»", 4, y, theme::GOLD, Align::Left, UiTag::Cursor);
        }
        RatChip(c, 12.0f, y + 2.5f, 3.4f, i);

        UiItem& back = c.Box(18, y + 1, 20, 3, C(theme::BLACK), UiTag::BarBack, 1.5f);
        back.borderColor = C(theme::DARK_GOLD);
        back.border = std::max(0.75f, 0.15f * c.Px());
        UiItem& fill = c.Box(18, y + 1, 20.0f * SpeedBar(game, i), 3, C(theme::EMERALD * 1.2f), UiTag::BarFill, 1.5f);
        fill.color2 = C(theme::FELT);
        fill.gradient = true;
        const glm::vec3 text = selected ? theme::IVORY : theme::DIM_IVORY;
        c.Text(SpeedText(game, i), 42, y, text);
        c.Text(SizeLabel(season.GetRoster()[static_cast<std::size_t>(i)].size), 74, y, text);
        RatMarkers(c, game, i, 80, y);
        c.Text("ODD " + FormatOdd(plan->odds.odds[static_cast<std::size_t>(i)]), W - 5, y, theme::GOLD, Align::Right,
               UiTag::Text, FontRole::Display, TEXT, selected ? theme::GLOW_NEON : theme::GLOW_SOFT);
    }

    // Saldo e valor da aposta como fichas sobre o feltro
    UiItem& felt = c.Box(3, footerY - 1.5f, W - 6, 10, C(theme::FELT), UiTag::Decor, 1.5f);
    felt.color2 = C(theme::DARK_FELT);
    felt.gradient = true;
    felt.borderColor = C(theme::DARK_GOLD);
    felt.border = std::max(0.75f, 0.2f * c.Px());
    c.Text("SALDO " + std::to_string(game.GetWallet().balance), 6, footerY + 1, theme::IVORY, Align::Left,
           UiTag::Text, FontRole::Display);
    c.Text("APOSTA " + std::to_string(game.GetStake()), W - 6, footerY + 1, theme::GOLD, Align::Right, UiTag::Text,
           FontRole::Display, TEXT, theme::GLOW_NEON);
    if (game.GetWallet().balance <= 0)
        c.TextCentered("SEM SALDO: SÓ ASSISTINDO", W, footerY + 11, theme::LOSE);
    c.TextCentered("SETAS: RATO E VALOR DA APOSTA", W, footerY + 18, theme::DIM_IVORY);
    const bool last = game.GetTurnIndex() + 1 >= game.PlayerCount();
    c.TextCentered(last ? "ENTER APOSTA   ·   TAB BASTIDORES" : "ENTER APOSTA E PASSA   ·   TAB VOLTA", W,
                   footerY + 25, theme::DIM_IVORY);
}

// ---------------------------------------------------------------------------
// Arena: cronômetro, selos das apostas e resultado
// ---------------------------------------------------------------------------

void BuildTimer(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Race& race, float px)
{
    const float margin = 3.0f * px;
    const std::string text = hud::FormatTimer(race.GetElapsed());
    Canvas probe(out, fonts, {0.0f, 0.0f}, px);
    const float textW = probe.MonoWidth("00:00.00", FontRole::Display, TEXT);
    const float w = textW + 5.0f, h = TEXT + 5.0f;
    Canvas c(out, fonts, {screen.x - margin - w * px, screen.y - margin}, px);
    UiItem& box = c.Box(0, 0, w, h, C(theme::BLACK), UiTag::Timer, 1.5f);
    box.color2 = C(theme::DARK_RED);
    box.gradient = true;
    box.borderColor = C(theme::GOLD);
    box.border = std::max(1.0f, 0.3f * px);
    glm::vec3 color = theme::GOLD;
    float glow = theme::GLOW_SOFT;
    if (race.GetPhase() == RacePhase::Finished) {
        color = RatColor(race.GetWinner());
        glow = theme::GLOW_NEON;
    }
    c.MonoText(text, 2.5f, 2.5f, color, UiTag::Timer, FontRole::Display, TEXT, glow);
}

// Selos das apostas no canto superior esquerdo: um por jogador, empilhados.
// Com um jogador só, o selo clássico "APOSTA 10 x2.50".
void BuildBetBadges(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float px)
{
    const float margin = 3.0f * px;
    const std::vector<BetRecord>& bets = game.GetBets();
    const bool multi = game.PlayerCount() > 1;
    float y = 0.0f;
    Canvas c(out, fonts, {margin, screen.y - margin}, px);
    for (std::size_t p = 0; p < bets.size(); ++p) {
        const BetRecord& bet = bets[p];
        if (!bet.placed) continue;
        std::string text = bet.stake > 0 ? std::to_string(bet.stake) + " x" + FormatOdd(bet.odd) : "SEM APOSTA";
        text = multi ? game.GetPlayerName(static_cast<int>(p)) + "  " + text : "APOSTA  " + text;
        const float h = 9.0f;
        const float w = 2.0f + 6.0f + 2.5f + c.Width(text, FontRole::Display) + 3.0f;
        UiItem& badge = c.Box(0, y, w, h, C(theme::BLACK), UiTag::Panel, 1.5f);
        badge.color2 = C(theme::DARK_RED);
        badge.gradient = true;
        badge.borderColor = C(theme::DARK_GOLD);
        badge.border = std::max(0.75f, 0.25f * px);
        RatChip(c, 5.0f, y + 4.5f, 3.0f, bet.rat, false);
        const bool won = game.GetPhase() == GamePhase::Result && bet.payout > 0;
        c.Text(text, 10.5f, y + 2, won ? theme::WIN : theme::GOLD, Align::Left, UiTag::Text, FontRole::Display, TEXT,
               theme::GLOW_SOFT);
        y += h + 1.0f;
    }
}

// Ganho (+) ou perda (-) da aposta de um jogador
void BetOutcome(Canvas& c, const BetRecord& bet, float x, float y)
{
    if (bet.payout > 0)
        c.Text("+" + std::to_string(bet.payout), x, y, theme::WIN, Align::Right, UiTag::Text, FontRole::Display);
    else if (bet.stake > 0)
        c.Text("-" + std::to_string(bet.stake), x, y, theme::LOSE, Align::Right, UiTag::Text, FontRole::Display);
    else c.Text("SEM APOSTA", x, y, theme::DIM_IVORY, Align::Right);
}

// Painel do resultado. Fica fora do centro para não cobrir o vencedor (que a
// câmera enquadra em VictoryFocusRect): à direita em telas deitadas, em cima em
// telas em pé, sempre abaixo da faixa do cronômetro.
struct ResultGeometry
{
    float W = 130.0f, H = 0.0f; // em unidades do painel
    float px = 1.0f;
    glm::vec2 topLeft{0.0f};
    float margin = 0.0f;
    float hudTop = 0.0f; // y (pixels) abaixo do qual a faixa do cronômetro não chega
    bool portrait = false;
    float newsY = 0.0f, footY = 0.0f;
    std::size_t lines = 0;
};

ResultGeometry ComputeResultGeometry(const Game& game, const glm::vec2& screen)
{
    ResultGeometry g;
    const bool multi = game.PlayerCount() > 1;
    g.lines = std::min<std::size_t>(game.GetNews().size(), 6);
    const float playersY = 15.0f;
    const float playersH = multi ? static_cast<float>(game.PlayerCount()) * 7.0f + 2.0f : 17.0f;
    g.newsY = playersY + playersH;
    g.footY = g.newsY + static_cast<float>(g.lines) * 7.0f + (g.lines > 0 ? 3.0f : 0.0f);
    g.H = g.footY + 10.0f;

    const float hudPx = HudPixelSize(screen);
    g.margin = 3.0f * hudPx;
    g.hudTop = screen.y - (3.0f + 10.0f + 2.0f) * hudPx; // margem + cronômetro + folga
    const float bandH = std::max(1.0f, g.hudTop - g.margin);
    g.portrait = screen.y > screen.x;
    if (g.portrait) {
        // Em cima, centralizado, com no máximo 60% da altura livre
        const Rect area{{screen.x * 0.5f, bandH * 0.3f}, {screen.x * 0.5f, bandH * 0.3f}};
        g.px = std::floor(std::max(1.0f, PanelPixelSize(screen, area, g.W, g.H)));
        g.topLeft = {std::floor((screen.x - g.W * g.px) * 0.5f), std::floor(g.hudTop)};
    } else {
        // À direita, centralizado na faixa abaixo do cronômetro, com no máximo 60% da largura
        const Rect area{{screen.x * 0.3f, bandH * 0.5f}, {screen.x * 0.3f, bandH * 0.5f}};
        g.px = std::floor(std::max(1.0f, PanelPixelSize(screen, area, g.W, g.H)));
        g.topLeft = {std::floor(screen.x - g.margin - g.W * g.px),
                     std::floor(g.margin + (bandH + g.H * g.px) * 0.5f)};
    }
    return g;
}

void BuildResult(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game)
{
    const bool multi = game.PlayerCount() > 1;
    const BetRecord& bet = game.GetBet();
    const std::vector<std::string>& news = game.GetNews();
    const ResultGeometry g = ComputeResultGeometry(game, screen);
    const float W = g.W, H = g.H;
    const float playersY = 15.0f;
    Canvas c(out, fonts, g.topLeft, g.px);
    PanelBox(c, 0, 0, W, H);
    HeaderBand(c, 3, 2.5f, W - 6, 10);

    const std::string winnerText = "VENCEU " + Upper(RatColorName(bet.winner)) + "!";
    const float lineWidth = 7.0f + 3.0f + c.Width(winnerText, FontRole::Shadow, 6.0f);
    const float x0 = (W - lineWidth) * 0.5f;
    RatChip(c, x0 + 3.5f, 7.5f, 3.6f, bet.winner);
    c.Text(winnerText, x0 + 10, 4.5f, theme::GOLD, Align::Left, UiTag::Text, FontRole::Shadow, 6.0f,
           theme::GLOW_NEON, true);

    if (multi) {
        // Uma linha por jogador: nome, resultado da aposta e saldo
        for (int p = 0; p < game.PlayerCount(); ++p) {
            const float y = playersY + static_cast<float>(p) * 7.0f;
            c.Text(game.GetPlayerName(p), 6, y, theme::IVORY);
            BetOutcome(c, game.GetBets()[static_cast<std::size_t>(p)], 92, y);
            c.Text(std::to_string(game.GetSeason().GetWallet(p).balance), W - 6, y, theme::IVORY, Align::Right,
                   UiTag::Text, FontRole::Display);
        }
    } else {
        if (bet.payout > 0)
            c.TextCentered("VOCÊ GANHOU " + std::to_string(bet.payout), W, playersY, theme::WIN, FontRole::Display,
                           6.0f, theme::GLOW_NEON);
        else if (bet.stake > 0)
            c.TextCentered("VOCÊ PERDEU " + std::to_string(bet.stake), W, playersY, theme::LOSE, FontRole::Display,
                           6.0f);
        else c.TextCentered("SEM APOSTA", W, playersY, theme::DIM_IVORY, FontRole::Display, 6.0f);
        c.TextCentered("SALDO " + std::to_string(game.GetWallet().balance), W, playersY + 9, theme::IVORY,
                       FontRole::Display);
    }
    for (std::size_t i = 0; i < g.lines; ++i)
        c.TextCentered(news[i], W, g.newsY + static_cast<float>(i) * 7.0f, theme::GOLD);
    c.TextCentered(game.GetSeason().IsOver() ? "ENTER VER O PLACAR" : "ENTER PRÓXIMA CORRIDA", W, g.footY,
                   theme::DIM_IVORY);
}

// ---------------------------------------------------------------------------
// Telas de mesa sem mapa
// ---------------------------------------------------------------------------

// Um jogador: detalhes da temporada dele
void BuildSeasonOverSolo(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float time)
{
    const Season& season = game.GetSeason();
    const PlayerAccount& a = season.GetPlayer(0);
    const float W = 120.0f, H = 80.0f;
    Canvas c = CenteredPanel(out, fonts, screen, W, H);
    PanelBox(c, 0, 0, W, H);
    PushBulbs(out, c.Area(0, 0, W, H), 2.6f * c.Px(), 5.0f * c.Px(), 0.6f * c.Px(), time, 2.0f);
    c.TextCentered("FIM DA TEMPORADA", W, 5, theme::GOLD, FontRole::Shadow, 7.0f, theme::GLOW_NEON, true);
    const int start = season.GetConfig().startingBalance;
    const int score = a.Score();
    c.TextCentered("PLACAR " + std::to_string(score), W, 17, score >= start ? theme::WIN : theme::LOSE,
                   FontRole::Display, 6.0f, theme::GLOW_SOFT);
    const char* labels[] = {"SALDO", "DÍVIDA", "MAIOR GANHO", "MAIOR PERDA", "PATROCÍNIOS"};
    const int values[] = {a.wallet.balance, a.debt, a.biggestWin, a.biggestLoss, a.sponsorIncome};
    for (int i = 0; i < 5; ++i) {
        const float y = 29.0f + static_cast<float>(i) * 7.0f;
        c.Text(labels[i], 9, y, theme::DIM_IVORY);
        const glm::vec3 color = i == 1 && a.debt > 0 ? theme::LOSE : theme::IVORY;
        c.Text(std::to_string(values[i]), W - 9, y, color, Align::Right, UiTag::Text, FontRole::Display);
    }
    if (a.wentBroke) c.TextCentered("FALIU NA TEMPORADA", W, 64, theme::LOSE);
    c.TextCentered("ENTER NOVA TEMPORADA", W, 71, theme::DIM_IVORY);
}

// Vários jogadores: ranking pelo placar (saldo - dívida)
void BuildSeasonOverRanking(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game,
                            float time)
{
    const Season& season = game.GetSeason();
    const std::vector<int> ranking = season.Ranking();
    const int n = static_cast<int>(ranking.size());
    const float rowsTop = 36.0f, rowStep = 7.5f;
    const float footY = rowsTop + static_cast<float>(n) * rowStep + 4.0f;
    const float W = 150.0f, H = footY + 10.0f;
    Canvas c = CenteredPanel(out, fonts, screen, W, H);
    PanelBox(c, 0, 0, W, H);
    PushBulbs(out, c.Area(0, 0, W, H), 2.6f * c.Px(), 5.0f * c.Px(), 0.6f * c.Px(), time, 2.0f);
    c.TextCentered("FIM DA TEMPORADA", W, 5, theme::GOLD, FontRole::Shadow, 7.0f, theme::GLOW_NEON, true);

    const int best = season.Score(ranking[0]);
    const bool tie = n > 1 && season.Score(ranking[1]) == best;
    c.TextCentered(tie ? std::string("EMPATE NO TOPO") : "CAMPEÃO: " + season.GetPlayer(ranking[0]).name, W, 16,
                   theme::WIN, FontRole::Display, 6.0f, theme::GLOW_SOFT);

    const float saldoX = 92.0f, debtX = 118.0f, scoreX = W - 7.0f;
    c.Text("JOGADOR", 7, 27, theme::DIM_IVORY);
    c.Text("SALDO", saldoX, 27, theme::DIM_IVORY, Align::Right);
    c.Text("DÍV", debtX, 27, theme::DIM_IVORY, Align::Right);
    c.Text("PLACAR", scoreX, 27, theme::DIM_IVORY, Align::Right);

    const int start = season.GetConfig().startingBalance;
    for (int i = 0; i < n; ++i) {
        const PlayerAccount& a = season.GetPlayer(ranking[static_cast<std::size_t>(i)]);
        const float y = rowsTop + static_cast<float>(i) * rowStep;
        const bool top = a.Score() == best;
        if (top) HighlightRow(c, 3, y - 1.5f, W - 6, 8);
        c.Text(std::to_string(i + 1), 7, y, top ? theme::GOLD : theme::DIM_IVORY, Align::Left, UiTag::Text,
               FontRole::Display);
        c.Text(a.name, 15, y, top ? theme::GOLD : theme::IVORY);
        c.Text(std::to_string(a.wallet.balance), saldoX, y, theme::IVORY, Align::Right, UiTag::Text,
               FontRole::Display);
        c.Text(std::to_string(a.debt), debtX, y, a.debt > 0 ? theme::LOSE : theme::DIM_IVORY, Align::Right,
               UiTag::Text, FontRole::Display);
        c.Text(std::to_string(a.Score()), scoreX, y, a.Score() >= start ? theme::WIN : theme::LOSE, Align::Right,
               UiTag::Text, FontRole::Display);
    }
    c.TextCentered("ENTER NOVA TEMPORADA", W, footY, theme::DIM_IVORY);
}

// Cadastro dos jogadores: letreiro do jogo, lista de nomes e a linha sendo digitada
void BuildLobby(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float time)
{
    const std::vector<std::string>& names = game.GetLobbyNames();
    const int count = static_cast<int>(names.size());
    const float titleH = 34.0f;
    const float rowsTop = titleH + 13.0f, rowStep = 7.5f;
    const float footY = rowsTop + static_cast<float>(MAX_PLAYERS) * rowStep + 3.0f; // altura fixa: não pula
    const float W = 140.0f, H = footY + 31.0f;
    Canvas c = CenteredPanel(out, fonts, screen, W, H);
    PanelBox(c, 0, 0, W, H);

    // Letreiro com lâmpadas
    UiItem& sign = c.Box(6, 4, W - 12, titleH - 4, C(theme::RED), UiTag::Frame, 3.0f);
    sign.color2 = C(theme::DARK_RED);
    sign.gradient = true;
    sign.borderColor = C(theme::GOLD);
    sign.border = std::max(1.0f, 0.5f * c.Px());
    PushBulbs(out, c.Area(6, 4, W - 12, titleH - 4), 2.6f * c.Px(), 4.6f * c.Px(), 0.62f * c.Px(), time, 1.5f);
    c.TextCentered("RATS", W, 9, theme::GOLD, FontRole::Marquee, 13.0f, theme::GLOW_NEON);
    c.TextCentered("CASSINO DE LABORATÓRIO", W, 24.5f, theme::IVORY, FontRole::Display, 3.6f);

    c.TextCentered("JOGADORES  " + std::to_string(count) + " DE " + std::to_string(MAX_PLAYERS), W, titleH + 3, theme::GOLD,
                   FontRole::Display, TEXT, theme::GLOW_SOFT);

    for (int i = 0; i < count; ++i) {
        const float y = rowsTop + static_cast<float>(i) * rowStep;
        c.Text(std::to_string(i + 1), 7, y, theme::DIM_IVORY, Align::Left, UiTag::Text, FontRole::Display);
        c.Text(names[static_cast<std::size_t>(i)], 15, y, theme::IVORY);
    }
    if (count < MAX_PLAYERS) {
        // Linha de digitação: destacada, com cursor depois do texto
        const float y = rowsTop + static_cast<float>(count) * rowStep;
        const std::string& draft = game.GetNameDraft();
        HighlightRow(c, 3, y - 1.5f, W - 6, 8);
        c.Text(std::to_string(count + 1), 7, y, theme::GOLD, Align::Left, UiTag::Text, FontRole::Display);
        c.Text(draft, 15, y, theme::GOLD);
        const float caretX = 15.0f + c.Width(draft) + (draft.empty() ? 0.0f : 1.0f);
        // Cursor piscando suave (nunca some: continua marcando a posição)
        const float blink = 0.55f + 0.45f * std::cos(time * 6.0f);
        UiItem& caret = c.Box(caretX, y - 0.5f, 1.2f, 6, C(theme::GOLD, blink), UiTag::Cursor);
        caret.glow = theme::GLOW_SOFT;
    }

    if (!game.GetMessage().empty()) c.TextCentered(game.GetMessage(), W, footY, theme::LOSE);
    c.TextCentered("DIGITE O NOME E ENTER", W, footY + 9, theme::DIM_IVORY);
    if (count > 0) c.TextCentered("ENTER SEM NOME COMEÇA", W, footY + 16, theme::IVORY);
    else c.TextCentered("ATÉ " + std::to_string(MAX_PLAYERS) + " JOGADORES", W, footY + 16, theme::DIM_IVORY);
    c.TextCentered("APAGAR CORRIGE", W, footY + 23, theme::DIM_IVORY);
}

// Troca de jogador: "VEZ DE FULANO"
void BuildHandoff(UiFrame& out, const FontSet& fonts, const glm::vec2& screen, const Game& game, float time)
{
    const Season& season = game.GetSeason();
    const int player = game.GetCurrentPlayer();
    const float W = 120.0f, H = 56.0f;
    Canvas c = CenteredPanel(out, fonts, screen, W, H);
    PanelBox(c, 0, 0, W, H);
    PushBulbs(out, c.Area(0, 0, W, H), 2.6f * c.Px(), 5.0f * c.Px(), 0.6f * c.Px(), time, 1.5f);
    c.TextCentered(RaceLabel(season), W, 6, theme::DIM_IVORY, FontRole::Display);
    c.TextCentered("VEZ DE", W, 15, theme::IVORY, FontRole::Display);
    c.TextCentered(game.GetPlayerName(player), W, 23, theme::GOLD, FontRole::Shadow, 9.0f, theme::GLOW_NEON, true);
    c.TextCentered("SALDO " + std::to_string(season.GetWallet(player).balance), W, 37, theme::IVORY,
                   FontRole::Display);
    c.TextCentered("ENTER COMEÇA", W, 46, theme::DIM_IVORY);
}

} // namespace

float MarqueeBulb(float time, int index, float speed)
{
    // Uma acesa a cada três, correndo pela fila; bordas suaves para não piscar duro
    const float phase = time * speed - static_cast<float>(index) / 3.0f;
    const float wave = 0.5f + 0.5f * std::cos(2.0f * PI * phase);
    return std::clamp(std::pow(wave, 6.0f) * 1.15f, 0.0f, 1.0f);
}

float HudPixelSize(const glm::vec2& screen)
{
    // Pela altura (mínimo 2), mas limitado pela largura: selo da aposta com o
    // nome do jogador (~100 unidades) + cronômetro (~36) + margens precisam
    // caber lado a lado.
    constexpr float HUD_UNITS_WIDE = 150.0f;
    const float byHeight = std::max(2.0f, std::round(screen.y / 160.0f));
    return std::max(1.0f, std::min(byHeight, std::floor(screen.x / HUD_UNITS_WIDE)));
}

UiFrame BuildScreenUi(const Game& game, const UiContext& ctx)
{
    UiFrame out;
    const glm::vec2 screen = ctx.screen;
    if (screen.x <= 0.0f || screen.y <= 0.0f || !ctx.fonts) return out; // janela minimizada
    const FontSet& fonts = *ctx.fonts;

    const float hudPx = HudPixelSize(screen);
    switch (ctx.phase) {
    case GamePhase::Lobby:
        BuildLobby(out, fonts, screen, game, ctx.time);
        break;
    case GamePhase::Preparing:
        BuildJackpot(out, fonts, screen, game, ctx, RaceLabel(game.GetSeason()), MapLabel(game.GetMap()),
                     "CALCULANDO AS ODDS...");
        break;
    case GamePhase::Handoff:
        BuildHandoff(out, fonts, screen, game, ctx.time);
        break;
    case GamePhase::Backstage:
        BuildBackstage(out, fonts, screen, game, ctx.time);
        break;
    case GamePhase::Betting:
        BuildBetting(out, fonts, screen, game, ctx.time);
        break;
    case GamePhase::Resolving:
        BuildJackpot(out, fonts, screen, game, ctx, "PREPARANDO A PISTA", MapLabel(game.GetMap()),
                     "OS CAPANGAS ESTÃO AGINDO...");
        break;
    case GamePhase::Racing:
        BuildBetBadges(out, fonts, screen, game, hudPx);
        if (game.GetRace()) BuildTimer(out, fonts, screen, *game.GetRace(), hudPx);
        break;
    case GamePhase::Result:
        // Sem os selos de aposta: o painel já mostra o resultado de cada jogador,
        // e o canto fica livre para o vencedor (VictoryFocusRect)
        if (game.GetRace()) BuildTimer(out, fonts, screen, *game.GetRace(), hudPx);
        BuildResult(out, fonts, screen, game);
        break;
    case GamePhase::SeasonOver:
        if (game.PlayerCount() > 1) BuildSeasonOverRanking(out, fonts, screen, game, ctx.time);
        else BuildSeasonOverSolo(out, fonts, screen, game, ctx.time);
        break;
    }
    return out;
}

Rect VictoryFocusRect(const Game& game, const glm::vec2& screen)
{
    if (game.GetPhase() != GamePhase::Result || !(screen.x > 0.0f) || !(screen.y > 0.0f)) return Rect{};
    const ResultGeometry g = ComputeResultGeometry(game, screen);
    glm::vec2 lo(g.margin), hi;
    if (g.portrait) {
        // Abaixo do painel, na largura toda
        hi = {screen.x - g.margin, g.topLeft.y - g.H * g.px - g.margin};
    } else {
        // À esquerda do painel, abaixo da faixa do cronômetro
        hi = {g.topLeft.x - g.margin, g.hudTop};
    }
    if (hi.x <= lo.x || hi.y <= lo.y) return Rect{};
    return Rect{(lo + hi) * 0.5f, (hi - lo) * 0.5f};
}
