#version 330 core

// Glifos com instancing: um quad por glifo, recortado do atlas. Layout em
// src/UiRenderer.cpp.
layout (location = 0) in vec2 aCorner;     // [0, 1]^2
layout (location = 1) in vec4 aRect;       // min.xy, max.xy (pixels)
layout (location = 2) in vec4 aUv;         // uv no canto min, uv no canto max
layout (location = 3) in vec4 aColor;      // rgb já multiplicado pelo brilho, alfa

uniform mat4 projection;

out vec2 vUv;
out vec4 vColor;

void main()
{
    vUv = mix(aUv.xy, aUv.zw, aCorner);
    vColor = aColor;
    gl_Position = projection * vec4(mix(aRect.xy, aRect.zw, aCorner), 0.0, 1.0);
}
