#version 330 core

in vec3 vNormal;
in vec2 vTexCoord;

uniform vec3 color;          // cor sólida, ou tinta multiplicada pelo sprite
uniform vec3 lightDirection; // direção para a luz, espaço do mundo
uniform int useTexture;      // 1: desenha o sprite (sem iluminação)
uniform sampler2D sprite;
uniform float fade;          // 0 opaco (padrão), 1 invisível
uniform vec4 topColor;       // a > 0: faces voltadas para cima (+Z) usam rgb * a (friso que brilha)

out vec4 FragColor;

const float AMBIENT = 0.25;

void main()
{
    float alpha = 1.0 - clamp(fade, 0.0, 1.0);
    if (useTexture != 0) {
        vec4 texel = texture(sprite, vTexCoord);
        if (texel.a < 0.5) discard; // GIF: transparência binária
        FragColor = vec4(texel.rgb * color, alpha);
        return;
    }
    vec3 n = normalize(vNormal);
    vec3 base = (topColor.a > 0.0 && n.z > 0.9) ? topColor.rgb * topColor.a : color;
    float diffuse = max(dot(n, normalize(lightDirection)), 0.0);
    FragColor = vec4(base * (AMBIENT + (1.0 - AMBIENT) * diffuse), alpha);
}
