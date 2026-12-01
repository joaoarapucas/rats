#version 330 core

// Formas da interface com instancing: um quad por forma, desenhada por
// distância com sinal (SDF) no fragment shader. Layout em src/UiRenderer.cpp.
layout (location = 0) in vec2 aCorner;       // [-1, 1]^2
layout (location = 1) in vec4 aRect;         // centro.xy, meia-largura.xy (pixels)
layout (location = 2) in vec4 aFill;         // cor do topo (ou sólida)
layout (location = 3) in vec4 aFill2;        // cor da base do degradê; alfa 0 = sem degradê
layout (location = 4) in vec4 aBorderColor;
layout (location = 5) in vec4 aParams;       // raio, borda, forma (0 caixa, 1 círculo, 2 ficha; +4 = degradê), brilho

uniform mat4 projection; // ortográfica em pixels de tela

out vec2 vLocal;
out vec2 vHalf;
out vec4 vFill;
out vec4 vFill2;
out vec4 vBorderColor;
out vec4 vParams;

const float AA_MARGIN = 1.5; // pixels além da forma, para a borda suavizada

void main()
{
    vHalf = aRect.zw;
    vLocal = aCorner * (aRect.zw + AA_MARGIN);
    vFill = aFill;
    vFill2 = aFill2;
    vBorderColor = aBorderColor;
    vParams = aParams;
    gl_Position = projection * vec4(aRect.xy + vLocal, 0.0, 1.0);
}
