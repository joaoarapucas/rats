#version 330 core

in vec2 vLocal;
in vec2 vHalf;
in vec4 vFill;
in vec4 vFill2;
in vec4 vBorderColor;
in vec4 vParams;

out vec4 FragColor;

const float PI = 3.14159265;

// Distância com sinal a uma caixa de cantos arredondados (negativa dentro)
float BoxDistance(vec2 p, vec2 halfSize, float radius)
{
    vec2 q = abs(p) - halfSize + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

void main()
{
    int code = int(vParams.z + 0.5);
    int shape = code % 4;
    bool gradient = code >= 4;
    float border = vParams.y;
    float glow = vParams.w;
    float radius = min(vParams.x, min(vHalf.x, vHalf.y));
    float circleRadius = min(vHalf.x, vHalf.y);

    float d = shape == 0 ? BoxDistance(vLocal, vHalf, radius) : length(vLocal) - circleRadius;
    float aa = max(fwidth(d), 1e-3) * 0.85;
    float coverage = 1.0 - smoothstep(-aa, aa, d);
    if (coverage <= 0.0) discard;

    // Degradê vertical: fill no topo, fill2 na base
    float t = clamp(vLocal.y / max(vHalf.y, 1e-3) * 0.5 + 0.5, 0.0, 1.0);
    vec4 fill = gradient ? mix(vFill2, vFill, t) : vFill;
    vec4 edge = vBorderColor;

    if (shape == 2) {
        // Ficha de cassino: listras na borda, anel interno e brilho no centro
        float r = length(vLocal) / circleRadius;
        float angle = atan(vLocal.y, vLocal.x);
        float stripe = step(0.5, fract(angle / (2.0 * PI) * 8.0 + 0.0625));
        edge = mix(vec4(fill.rgb * 0.55, fill.a), vBorderColor, stripe);
        float ring = 1.0 - smoothstep(0.0, aa / circleRadius * 1.5, abs(r - 0.62) - 0.035);
        fill.rgb = mix(fill.rgb, vBorderColor.rgb * 0.9, ring * 0.8);
        fill.rgb *= 0.85 + 0.3 * (1.0 - r) * (0.6 + 0.4 * (vLocal.y / circleRadius));
    }

    float inBorder = border > 0.0 ? smoothstep(-border - aa, -border + aa, d) : 0.0;
    vec4 color = mix(fill, edge, inBorder);
    color.rgb *= glow;
    color.a *= coverage;
    if (color.a <= 0.002) discard;
    FragColor = color;
}
