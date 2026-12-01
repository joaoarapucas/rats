#version 330 core

// Desfoque gaussiano separável (9 amostras efetivas com 5 leituras lineares).
in vec2 vUv;

uniform sampler2D source;
uniform vec2 direction; // texel * (1, 0) ou texel * (0, 1)

out vec4 FragColor;

void main()
{
    const float w0 = 0.2270270270;
    const float w1 = 0.3162162162;
    const float w2 = 0.0702702703;
    const float o1 = 1.3846153846;
    const float o2 = 3.2307692308;
    vec3 c = texture(source, vUv).rgb * w0;
    c += texture(source, vUv + direction * o1).rgb * w1;
    c += texture(source, vUv - direction * o1).rgb * w1;
    c += texture(source, vUv + direction * o2).rgb * w2;
    c += texture(source, vUv - direction * o2).rgb * w2;
    FragColor = vec4(c, 1.0);
}
