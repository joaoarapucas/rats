#version 330 core

// Composição final: cena + bloom, compressão suave dos realces, vinheta e grão.
in vec2 vUv;

uniform sampler2D scene;
uniform sampler2D bloomNear; // meia resolução
uniform sampler2D bloomFar;  // um quarto
uniform vec2 resolution;
uniform float time;
uniform float vignette;  // 0 desliga

out vec4 FragColor;

// Até 0.8 a cor passa intacta; acima disso comprime até 1 sem estourar o matiz
vec3 SoftClip(vec3 c)
{
    vec3 over = max(c - 0.8, 0.0);
    return min(c, 0.8) + 0.2 * (1.0 - exp(-over / 0.2));
}

float Hash(vec2 p)
{
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main()
{
    vec3 color = texture(scene, vUv).rgb;
    vec3 bloom = texture(bloomNear, vUv).rgb * 0.85 + texture(bloomFar, vUv).rgb * 0.75;
    color += bloom;
    color = SoftClip(color);

    // Vinheta: luz de mesa de jogo, bordas na penumbra
    vec2 d = (vUv - 0.5) * vec2(resolution.x / resolution.y, 1.0);
    float v = smoothstep(0.95, 0.25, length(d));
    color *= mix(1.0, v, vignette);

    // Grão de filme bem leve (evita faixas no degradê escuro)
    float grain = Hash(gl_FragCoord.xy + fract(time * 13.0) * 100.0) - 0.5;
    color += grain * 0.018;
    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
