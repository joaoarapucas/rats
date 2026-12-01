#version 330 core

// Instancing: os cantos do quad são por vértice; o resto, por instância
// (glVertexAttribDivisor = 1). Layout definido em src/ConfettiRenderer.cpp.
layout (location = 0) in vec2 aCorner;          // [-0.5, 0.5]^2
layout (location = 1) in vec4 aPositionAngleFlip; // x, y (pixels), ângulo (rad), cos(giro do papel)
layout (location = 2) in vec2 aSize;            // pixels
layout (location = 3) in vec3 aColor;

uniform mat4 projection; // ortográfica em pixels de tela

out vec3 vColor;

void main()
{
    float flip = aPositionAngleFlip.w;
    // O papel girando no próprio eixo: a largura visível encolhe com cos(giro)
    vec2 local = aCorner * aSize * vec2(flip, 1.0);
    float c = cos(aPositionAngleFlip.z);
    float s = sin(aPositionAngleFlip.z);
    vec2 rotated = vec2(c * local.x - s * local.y, s * local.x + c * local.y);
    gl_Position = projection * vec4(aPositionAngleFlip.xy + rotated, 0.0, 1.0);
    // Verso do papel um pouco mais escuro
    vColor = aColor * (flip >= 0.0 ? 1.0 : 0.65);
}
