#version 330 core

in vec3 vNormal;
in vec2 vTexCoord; // disponível para texturas

uniform vec3 color;
uniform vec3 lightDirection; // direção para a luz, espaço do mundo

out vec4 FragColor;

const float AMBIENT = 0.25;

void main()
{
    float diffuse = max(dot(normalize(vNormal), normalize(lightDirection)), 0.0);
    FragColor = vec4(color * (AMBIENT + (1.0 - AMBIENT) * diffuse), 1.0);
}
