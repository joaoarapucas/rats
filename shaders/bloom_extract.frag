#version 330 core

// Parte "acesa" da cena (acima de 1.0, em HDR), já reduzida pela metade com
// um filtro de 4 amostras.
in vec2 vUv;

uniform sampler2D source;
uniform vec2 texel; // 1 / tamanho da fonte

out vec4 FragColor;

const float THRESHOLD = 1.0;
const float KNEE = 0.35;

vec3 Bright(vec3 c)
{
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - THRESHOLD + KNEE, 0.0, 2.0 * KNEE);
    soft = soft * soft / (4.0 * KNEE + 1e-4);
    float contribution = max(soft, brightness - THRESHOLD) / max(brightness, 1e-4);
    return c * contribution;
}

void main()
{
    vec3 c = Bright(texture(source, vUv + texel * vec2(-0.5, -0.5)).rgb);
    c += Bright(texture(source, vUv + texel * vec2(0.5, -0.5)).rgb);
    c += Bright(texture(source, vUv + texel * vec2(-0.5, 0.5)).rgb);
    c += Bright(texture(source, vUv + texel * vec2(0.5, 0.5)).rgb);
    FragColor = vec4(c * 0.25, 1.0);
}
