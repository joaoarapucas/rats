#version 330 core

// Fundo procedural das telas. Modo 0: feltro verde da mesa, com fibras e a luz
// do lustre vindo de cima. Modo 1: carpete de cassino (losangos vermelhos e
// pretos com filetes dourados) atrás da arena, tingido pela cor do vencedor.
in vec2 vUv;

uniform int mode;
uniform vec2 resolution;
uniform float time;
uniform vec3 tint;
uniform float tintAmount;

out vec4 FragColor;

const vec3 FELT = vec3(0.030, 0.300, 0.150);
const vec3 DARK_FELT = vec3(0.010, 0.120, 0.060);
const vec3 RED = vec3(0.420, 0.030, 0.050);
const vec3 BLACK = vec3(0.030, 0.022, 0.022);
const vec3 GOLD = vec3(0.960, 0.760, 0.260);

float Hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float Noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1.0, 0.0)), u.x), mix(Hash(i + vec2(0.0, 1.0)), Hash(i + vec2(1.0)), u.x),
               u.y);
}

float Fbm(vec2 p)
{
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 4; ++i) {
        sum += amp * Noise(p);
        p = p * 2.03 + vec2(17.1, 9.2);
        amp *= 0.5;
    }
    return sum;
}

vec3 Felt(vec2 frag)
{
    vec2 p = frag / resolution.y;
    float aspect = resolution.x / resolution.y;
    // Fibras: ruído fino esticado em duas direções cruzadas
    float fibers = Fbm(p * vec2(420.0, 160.0)) * 0.5 + Fbm(p.yx * vec2(400.0, 150.0) + 3.7) * 0.5;
    float mottle = Fbm(p * 6.0);
    vec3 color = mix(DARK_FELT, FELT, 0.55 + 0.45 * mottle);
    color *= 0.82 + 0.36 * fibers;
    // Lustre: elipse de luz quente no alto, sombra nas bordas
    vec2 lamp = (vUv - vec2(0.5, 0.92)) * vec2(aspect * 0.75, 1.15);
    float light = 0.42 + 0.95 * exp(-dot(lamp, lamp) * 2.4);
    color *= light * vec3(1.06, 1.0, 0.9);
    return color;
}

vec3 Carpet(vec2 frag)
{
    float scale = resolution.y * 0.085;
    vec2 q = frag / scale;
    vec2 r = vec2(q.x + q.y, q.x - q.y) * 0.70710678;
    vec2 id = floor(r);
    vec2 cell = fract(r) - 0.5;
    float diamond = abs(cell.x) + abs(cell.y);
    float checker = mod(id.x + id.y, 2.0);
    vec3 color = mix(RED, BLACK, checker);
    // Losango interno e filetes dourados
    color = mix(color, mix(BLACK, RED, checker) * 1.1, step(diamond, 0.22));
    float line = 1.0 - smoothstep(0.0, 0.035, abs(diamond - 0.36));
    float grid = 1.0 - smoothstep(0.0, 0.03, min(abs(cell.x), abs(cell.y)));
    color = mix(color, GOLD * 0.55, line * 0.55 + grid * 0.18);
    float dotMark = 1.0 - smoothstep(0.05, 0.075, length(cell));
    color = mix(color, GOLD * 0.8, dotMark * 0.6);
    // Trama do tecido
    color *= 0.88 + 0.2 * Fbm(frag * 0.35);
    return color * 0.42;
}

void main()
{
    vec3 color = mode == 0 ? Felt(gl_FragCoord.xy) : Carpet(gl_FragCoord.xy);
    color = mix(color, color * 0.4 + tint * 0.5, clamp(tintAmount, 0.0, 1.0));
    FragColor = vec4(color, 1.0);
}
