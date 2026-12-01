#version 330 core

in vec3 vNormal;
in vec2 vTexCoord;

uniform vec3 color;          // cor sólida, ou tinta multiplicada pelo sprite
uniform vec3 lightDirection; // direção para a luz, espaço do mundo
uniform int useTexture;      // 1: desenha o sprite (sem iluminação)
uniform sampler2D sprite;

out vec4 FragColor;

const float AMBIENT = 0.25;

void main()
{
    if (useTexture != 0) {
        vec4 texel = texture(sprite, vTexCoord);
        if (texel.a < 0.5) discard; // GIF: transparência binária
        FragColor = vec4(texel.rgb * color, 1.0);
        return;
    }
    float diffuse = max(dot(normalize(vNormal), normalize(lightDirection)), 0.0);
    FragColor = vec4(color * (AMBIENT + (1.0 - AMBIENT) * diffuse), 1.0);
}
