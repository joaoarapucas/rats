#include "CameraRig.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace {

const glm::vec3 WORLD_UP(0.0f, 0.0f, 1.0f);

} // namespace

glm::mat4 ViewMatrix(const CameraPose& pose)
{
    return glm::lookAt(pose.eye, pose.target, WORLD_UP);
}

glm::mat4 SceneProjection(float fovYDeg, float aspect, float cameraDistance, const glm::vec2& arena)
{
    const float distance = std::max(cameraDistance, 1.0f);
    const float nearPlane = distance * 0.05f;
    const float farPlane = distance + 2.0f * glm::length(arena) + 1.0f;
    return glm::perspective(glm::radians(fovYDeg), std::max(aspect, 1e-3f), nearPlane, farPlane);
}

CameraPose OrbitPose(const glm::vec3& focus, float distance, float yawDeg, float pitchDeg)
{
    const float yaw = glm::radians(yawDeg);
    const float pitch = glm::radians(pitchDeg);
    const glm::vec3 offset(std::sin(yaw) * std::cos(pitch), -std::cos(yaw) * std::cos(pitch), std::sin(pitch));
    return CameraPose{focus + offset * distance, focus};
}

CameraPose AimAt(const glm::vec3& eye, const glm::vec3& point, const glm::vec2& ndc, float fovYDeg, float aspect)
{
    // Direção do ponto no espaço da câmera (antes de normalizar): (X, Y, -1)
    const float tanHalf = std::tan(glm::radians(fovYDeg) * 0.5f);
    const float X = ndc.x * tanHalf * aspect;
    const float Y = ndc.y * tanHalf;

    const glm::vec3 v = point - eye;
    const glm::vec2 vh(v.x, v.y);
    const float targetElevation = std::atan2(v.z, glm::length(vh));

    // Com a câmera inclinada θ para baixo (frente f = cosθ·h - sinθ·Z, direita r,
    // cima u = cosθ·Z + sinθ·h), a direção do ponto no mundo é X·r + Y·u + f:
    // vertical Y·cosθ - sinθ, horizontal X·r + (Y·sinθ + cosθ)·h. A elevação dessa
    // direção cai com θ: busca binária no θ que dá a elevação do ponto.
    auto elevationFor = [&](float theta) {
        const float vertical = Y * std::cos(theta) - std::sin(theta);
        const float horizontal = std::hypot(X, Y * std::sin(theta) + std::cos(theta));
        return std::atan2(vertical, horizontal);
    };
    float lo = glm::radians(-89.0f), hi = glm::radians(89.0f);
    for (int i = 0; i < 60; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (elevationFor(mid) > targetElevation) lo = mid;
        else hi = mid;
    }
    const float theta = 0.5f * (lo + hi);

    // Azimute: a parte horizontal X·r + b·h fica φ = atan2(X, b) à direita (sentido
    // horário visto de cima) de h; então h é a direção do ponto girada φ no anti-horário.
    const float b = Y * std::sin(theta) + std::cos(theta);
    const float phi = std::atan2(X, b);
    const glm::vec2 toPoint = glm::length(vh) > 1e-6f ? glm::normalize(vh) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 h(toPoint.x * std::cos(phi) - toPoint.y * std::sin(phi),
                      toPoint.x * std::sin(phi) + toPoint.y * std::cos(phi));
    const glm::vec3 forward(h.x * std::cos(theta), h.y * std::cos(theta), -std::sin(theta));
    return CameraPose{eye, eye + forward * glm::length(v)};
}

glm::vec4 ArenaBounds(const glm::vec2& arena, float aspect)
{
    const float arenaAspect = arena.x / arena.y;
    glm::vec2 view = arena;
    if (aspect > arenaAspect) view.x = arena.y * aspect;
    else view.y = arena.x / aspect;
    const glm::vec2 pad = (view - arena) * 0.5f;
    return {-pad.x, arena.x + pad.x, -pad.y, arena.y + pad.y};
}

glm::vec4 FocusBounds(const glm::vec2& point, float viewHeight, float aspect, const glm::vec2& ndc)
{
    const glm::vec2 half(viewHeight * aspect * 0.5f, viewHeight * 0.5f);
    const glm::vec2 center = point - ndc * half;
    return {center.x - half.x, center.x + half.x, center.y - half.y, center.y + half.y};
}

bool PointsInView(const std::vector<glm::vec3>& points, const glm::mat4& viewProjection, float margin)
{
    for (const glm::vec3& p : points) {
        const glm::vec4 clip = viewProjection * glm::vec4(p, 1.0f);
        if (!(clip.w > 0.0f)) return false;
        const float x = clip.x / clip.w, y = clip.y / clip.w;
        if (std::fabs(x) > margin || std::fabs(y) > margin) return false;
    }
    return true;
}

float FitOverviewDistance(const glm::vec2& arena, float height, float aspect, float fovYDeg, float yawDeg,
                          float pitchDeg, float margin)
{
    const glm::vec3 center(arena * 0.5f, 0.0f);
    std::vector<glm::vec3> points;
    for (float z : {0.0f, std::max(height, 0.0f)})
        for (float x : {0.0f, arena.x})
            for (float y : {0.0f, arena.y}) points.emplace_back(x, y, z);

    // near/far fixos e folgados: só x e y do NDC importam aqui
    const glm::mat4 projection = glm::perspective(glm::radians(fovYDeg), aspect, 1e-3f, 1e9f);
    auto fits = [&](float d) {
        return PointsInView(points, projection * ViewMatrix(OrbitPose(center, d, yawDeg, pitchDeg)), margin);
    };

    const float size = std::max({arena.x, arena.y, 1.0f});
    float hi = size;
    for (int i = 0; i < 60 && !fits(hi); ++i) hi *= 2.0f;
    float lo = 0.0f;
    while (hi - lo > hi * 1e-3f) {
        const float mid = 0.5f * (lo + hi);
        if (fits(mid)) hi = mid;
        else lo = mid;
    }
    return hi;
}

glm::mat4 BillboardModel(const glm::vec3& base, const glm::vec2& size, const glm::vec3& eye, float lean)
{
    const glm::vec3 toEye = eye - base;
    glm::vec3 horizontal(toEye.x, toEye.y, 0.0f);
    const float length = glm::length(horizontal);
    horizontal = length > 1e-6f ? horizontal / length : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 right = glm::cross(WORLD_UP, horizontal);

    // Inclinação: gira frente e cima em torno de `right` por lean * elevação da câmera
    const float elevation = std::atan2(toEye.z, std::max(length, 1e-6f));
    const float tilt = glm::clamp(lean, 0.0f, 1.0f) * elevation;
    const glm::vec3 facing = horizontal * std::cos(tilt) + WORLD_UP * std::sin(tilt);
    const glm::vec3 up = WORLD_UP * std::cos(tilt) - horizontal * std::sin(tilt);

    // Colunas: X local -> direita (largura), Y local (normal) -> frente, Z local -> baixo (altura)
    glm::mat4 model(1.0f);
    model[0] = glm::vec4(right * size.x, 0.0f);
    model[1] = glm::vec4(facing, 0.0f);
    model[2] = glm::vec4(-up * size.y, 0.0f);
    model[3] = glm::vec4(base + up * (size.y * 0.5f), 1.0f);
    return model;
}
