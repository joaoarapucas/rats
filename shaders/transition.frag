#version 330 core

// Transições entre telas, desenhadas sobre a imagem antiga (oldFrame, guardada
// no instante da troca) e a nova (newFrame, ao vivo).
//  style 0: só a tela nova.
//  style 1: chuva de fichas. Na primeira metade fichas caem e empilham de baixo
//           para cima até cobrir a tela antiga; na segunda giram e somem,
//           revelando a nova.
//  style 2: cartas. A tela vira um baralho de cartas inclinadas que viram em
//           onda diagonal, da tela antiga (frente) para a nova (verso).
in vec2 vUv;

uniform sampler2D oldFrame;
uniform sampler2D newFrame;
uniform int style;
uniform float progress; // [0, 1]
uniform vec2 resolution;

out vec4 FragColor;

const float PI = 3.14159265;
const vec3 GOLD = vec3(0.960, 0.760, 0.260);
const vec3 IVORY = vec3(0.960, 0.930, 0.860);

float Hash(vec2 p)
{
    p = fract(p * vec2(233.34, 851.73));
    p += dot(p, p + 23.45);
    return fract(p.x * p.y);
}

// Ficha vista de cima; p em unidades do raio (|p| <= 1)
vec3 ChipColor(vec2 p, float h, float spin)
{
    float r = length(p);
    float a = atan(p.y, p.x) + spin;
    vec3 base = h < 0.4 ? vec3(0.72, 0.06, 0.09) : (h < 0.75 ? vec3(0.07, 0.06, 0.06) : vec3(0.05, 0.45, 0.22));
    vec3 c = base;
    // Listras da borda
    float stripe = step(0.5, fract(a / (2.0 * PI) * 8.0 + h));
    c = mix(c, mix(base * 0.75, IVORY, stripe), step(0.76, r));
    // Anel dourado e miolo
    float ring = 1.0 - smoothstep(0.0, 0.025, abs(r - 0.62) - 0.03);
    c = mix(c, GOLD, ring);
    float dash = step(0.5, fract(a / (2.0 * PI) * 16.0)) * (1.0 - smoothstep(0.0, 0.02, abs(r - 0.44) - 0.015));
    c = mix(c, IVORY * 0.9, dash * 0.8);
    // Relevo: luz do alto à esquerda, borda escura
    c *= 0.82 + 0.3 * dot(normalize(vec2(-0.5, 0.8)), p);
    c *= 1.0 - smoothstep(0.9, 1.0, r) * 0.45;
    return c;
}

vec3 Chips(vec2 frag, vec3 oldColor, vec3 newColor)
{
    const float COVER_END = 0.5;
    const float FALL = 0.22; // fração da fase de cobertura que cada ficha leva caindo
    float cell = resolution.y / 6.5;
    float rows = ceil(resolution.y / cell) + 1.0;
    float u = clamp(progress / COVER_END, 0.0, 1.0);
    float v = clamp((progress - COVER_END) / (1.0 - COVER_END), 0.0, 1.0);
    bool reveal = progress > COVER_END;
    vec3 under = reveal ? newColor : oldColor;

    // As duas fichas mais altas da pilha sobre este pixel (para suavizar a borda)
    float topKey = -1.0, secondKey = -1.0;
    vec3 topColor = under, secondColor = under;
    float topCoverage = 0.0;
    float col0 = floor(frag.x / cell);
    for (int dc = -1; dc <= 1; ++dc) {
        float col = col0 + float(dc);
        for (int ri = 0; ri < 14; ++ri) {
            float row = float(ri);
            if (row >= rows) break;
            float h = Hash(vec2(col, row));
            float land = 0.06 + 0.62 * (row / rows) + 0.12 * h;
            if (u < land - FALL) continue; // ainda acima da tela
            float t = clamp((u - land + FALL) / FALL, 0.0, 1.0);
            vec2 center = vec2(col + 0.5 + 0.5 * mod(row, 2.0), row + 0.5) * cell;
            center.y += (1.0 - t * t) * (resolution.y + cell * 2.0); // queda acelerada
            float radius = cell * 0.74;
            float squeeze = 1.0, spin = 0.0;
            if (reveal) {
                // Somem em onda a partir do centro da tela, girando no próprio eixo
                float dist = length(center / resolution - 0.5);
                float start = 0.05 + dist * 0.75 + 0.12 * Hash(vec2(row, col));
                float k = clamp((v - start) / 0.28, 0.0, 1.0);
                squeeze = cos(k * PI * 0.5);
                radius *= 1.0 - k * k * 0.35;
                spin = k * 3.0;
                if (k >= 1.0) continue;
            }
            vec2 d = (frag - center) / vec2(max(squeeze, 0.02), 1.0);
            float dist = length(d);
            float aa = 1.2 / max(squeeze, 0.05);
            float coverage = 1.0 - smoothstep(radius - aa, radius, dist);
            if (coverage <= 0.0) continue;
            float key = land + row * 1e-3;
            vec3 color = ChipColor(d / radius, h, spin) * mix(0.55, 1.0, squeeze);
            if (key > topKey) {
                secondKey = topKey;
                secondColor = topCoverage > 0.0 ? topColor : under;
                topKey = key;
                topColor = color;
                topCoverage = coverage;
            } else if (key > secondKey) {
                secondKey = key;
                secondColor = color;
            }
        }
    }
    if (topKey < 0.0) return under;
    vec3 below = secondKey >= 0.0 ? secondColor : under;
    return mix(below, topColor, topCoverage);
}

vec3 Cards(vec2 frag, vec3 oldColor, vec3 newColor)
{
    const vec2 CARD = vec2(0.15, 0.21); // em alturas de tela
    const float ANGLE = -0.33;
    const float FLIP = 0.32;            // fração da transição que cada carta leva virando
    float aspect = resolution.x / resolution.y;
    vec2 p = frag / resolution.y;
    mat2 rot = mat2(cos(ANGLE), sin(ANGLE), -sin(ANGLE), cos(ANGLE));
    vec2 rp = rot * p;
    vec2 id = floor(rp / CARD);
    vec2 local = fract(rp / CARD) - 0.5;
    vec2 center = transpose(rot) * ((id + 0.5) * CARD);
    // Onda diagonal: canto superior esquerdo primeiro
    float s = clamp((center.x + (1.0 - center.y)) / (aspect + 1.0), 0.0, 1.0);
    float c = clamp((progress - s * (1.0 - FLIP - 0.06) - Hash(id) * 0.05) / FLIP, 0.0, 1.0);
    // Cartas paradas não aparecem: a tela antiga (antes) ou a nova (depois) fica inteira
    if (c <= 0.0) return oldColor;
    if (c >= 1.0) return newColor;
    float width = abs(cos(c * PI));
    vec2 halfCard = vec2(0.47 * width, 0.47);
    vec2 edge = (halfCard - abs(local)) * CARD; // distância à borda, em alturas de tela
    if (edge.x < 0.0 || edge.y < 0.0) return vec3(0.015, 0.09, 0.045); // feltro atrás da carta
    // Frente: tela antiga; verso: tela nova. De lado, aparece o dorso vermelho do baralho
    vec3 face = c < 0.5 ? oldColor : newColor;
    vec2 q = local * CARD / CARD.y * vec2(1.0 / max(width, 0.05), 1.0);
    float lattice = step(0.5, fract((q.x + q.y) * 14.0)) * step(0.5, fract((q.x - q.y) * 14.0));
    vec3 back = mix(vec3(0.55, 0.04, 0.07), vec3(0.75, 0.10, 0.12), lattice);
    face = mix(face, back, 1.0 - smoothstep(0.15, 0.6, width));
    float rim = 1.0 - smoothstep(0.002, 0.005, min(edge.x, edge.y));
    face = mix(face, IVORY, rim * 0.9);
    face *= 1.0 - 0.35 * sin(c * PI);
    return face;
}

void main()
{
    vec3 newColor = texture(newFrame, vUv).rgb;
    if (style == 0) {
        FragColor = vec4(newColor, 1.0);
        return;
    }
    vec3 oldColor = texture(oldFrame, vUv).rgb;
    vec3 color = style == 1 ? Chips(gl_FragCoord.xy, oldColor, newColor) : Cards(gl_FragCoord.xy, oldColor, newColor);
    FragColor = vec4(color, 1.0);
}
