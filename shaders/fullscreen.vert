#version 330 core

// Triângulo que cobre a tela inteira, sem buffers (gl_VertexID 0..2).
out vec2 vUv;

void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
