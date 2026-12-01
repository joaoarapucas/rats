#version 330 core

in vec2 vUv;
in vec4 vColor;

uniform sampler2D atlas; // R8: cobertura do glifo

out vec4 FragColor;

void main()
{
    float coverage = texture(atlas, vUv).r;
    if (coverage <= 0.002) discard;
    FragColor = vec4(vColor.rgb, vColor.a * coverage);
}
