// Testes da câmera do modo 3D: pose, enquadramento e billboard.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "CameraRig.h"
#include "Primitives.h"
#include "TestCheck.h"

namespace {

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool Near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::length(a - b) <= eps; }

void TestOrbitPose()
{
    const glm::vec3 focus(100.0f, 50.0f, 0.0f);
    const CameraPose south = OrbitPose(focus, 200.0f, 0.0f, 30.0f);
    CHECK(Near(south.target, focus));
    CHECK(Near(glm::length(south.eye - focus), 200.0f, 1e-2f));
    CHECK(Near(south.eye.x, focus.x));                 // yaw 0: ao sul, alinhada em X
    CHECK(south.eye.y < focus.y);
    CHECK(Near(south.eye.z, 200.0f * 0.5f, 1e-2f));    // altura = d * sin(30°)

    const CameraPose east = OrbitPose(focus, 10.0f, 90.0f, 0.0f);
    CHECK(Near(east.eye, focus + glm::vec3(10.0f, 0.0f, 0.0f)));

    // A view leva o foco para o eixo -Z, à distância d
    const glm::vec4 inView = ViewMatrix(south) * glm::vec4(focus, 1.0f);
    CHECK(Near(glm::vec3(inView), glm::vec3(0.0f, 0.0f, -200.0f), 1e-2f));
    // Cima da tela aponta para +Y do mundo (como no minimapa): um ponto ao norte do foco sobe na tela
    const glm::vec4 north = ViewMatrix(south) * glm::vec4(focus + glm::vec3(0.0f, 10.0f, 0.0f), 1.0f);
    CHECK(north.y > 0.0f);
    const glm::vec4 eastPoint = ViewMatrix(south) * glm::vec4(focus + glm::vec3(10.0f, 0.0f, 0.0f), 1.0f);
    CHECK(eastPoint.x > 0.0f);
}

void TestFitOverview()
{
    const glm::vec2 arenas[] = {{800.0f, 600.0f}, {300.0f, 900.0f}, {1600.0f, 200.0f}};
    const float aspects[] = {0.5f, 1.0f, 4.0f / 3.0f, 16.0f / 9.0f, 3.0f};
    const float yaws[] = {-8.0f, 0.0f, 8.0f, 45.0f};
    const float pitches[] = {35.0f, 55.0f, 80.0f};
    const float height = 20.0f, fov = 45.0f, margin = 0.95f;

    bool allFit = true, allTight = true, depthOk = true;
    for (const glm::vec2& arena : arenas) {
        std::vector<glm::vec3> corners;
        for (float z : {0.0f, height})
            for (float x : {0.0f, arena.x})
                for (float y : {0.0f, arena.y}) corners.emplace_back(x, y, z);
        for (float aspect : aspects) {
            for (float yaw : yaws) {
                for (float pitch : pitches) {
                    const float d = FitOverviewDistance(arena, height, aspect, fov, yaw, pitch, margin);
                    const glm::vec3 center(arena * 0.5f, 0.0f);
                    const glm::mat4 proj = SceneProjection(fov, aspect, d, arena);
                    const glm::mat4 vp = proj * ViewMatrix(OrbitPose(center, d, yaw, pitch));
                    allFit &= PointsInView(corners, vp, margin);
                    const glm::mat4 closer =
                        proj * ViewMatrix(OrbitPose(center, d * 0.98f, yaw, pitch));
                    allTight &= !PointsInView(corners, closer, margin);
                    // Todos os cantos dentro do intervalo de profundidade da projeção da cena
                    for (const glm::vec3& p : corners) {
                        const glm::vec4 clip = vp * glm::vec4(p, 1.0f);
                        depthOk &= clip.z / clip.w > -1.0f && clip.z / clip.w < 1.0f;
                    }
                }
            }
        }
    }
    CHECK(allFit);
    CHECK(allTight);
    CHECK(depthOk);

    // Campo de visão menor exige câmera mais longe
    const glm::vec2 arena(800.0f, 600.0f);
    CHECK(FitOverviewDistance(arena, height, 1.5f, 30.0f, 0.0f, 55.0f) >
          FitOverviewDistance(arena, height, 1.5f, 60.0f, 0.0f, 55.0f));
}

void TestBillboard()
{
    const MeshData quad = primitives::Plane(1.0f, 1.0f);
    CHECK(quad.vertices.size() == 4);
    if (quad.vertices.size() != 4) return;

    const glm::vec3 base(40.0f, 60.0f, -2.0f);
    const glm::vec2 size(32.0f, 24.0f);
    const glm::vec3 eyes[] = {{40.0f, -100.0f, 150.0f}, {300.0f, 60.0f, 20.0f}, {-50.0f, 200.0f, 80.0f},
                              {40.0f, 60.0f, 500.0f}};
    for (const glm::vec3& eye : eyes) {
        const glm::mat4 model = BillboardModel(base, size, eye);
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));

        float minZ = 1e9f, maxZ = -1e9f;
        glm::vec3 centroid(0.0f);
        std::vector<glm::vec3> world;
        bool uvUp = true;
        for (const Vertex& v : quad.vertices) {
            const glm::vec3 p = glm::vec3(model * glm::vec4(v.position, 1.0f));
            world.push_back(p);
            centroid += p * 0.25f;
            minZ = std::min(minZ, p.z);
            maxZ = std::max(maxZ, p.z);
        }
        // Topo da textura (v = 1) no alto, base (v = 0) no chão
        for (std::size_t i = 0; i < 4; ++i)
            uvUp &= quad.vertices[i].uv.y > 0.5f ? Near(world[i].z, maxZ) : Near(world[i].z, minZ);
        CHECK(uvUp);
        CHECK(Near(minZ, base.z) && Near(maxZ, base.z + size.y));
        CHECK(Near(centroid.x, base.x) && Near(centroid.y, base.y));

        // Largura: aresta horizontal de comprimento size.x
        float widest = 0.0f;
        for (const glm::vec3& a : world)
            for (const glm::vec3& b : world)
                if (Near(a.z, b.z)) widest = std::max(widest, glm::length(a - b));
        CHECK(Near(widest, size.x));

        // Normal horizontal, apontando para a câmera
        const glm::vec3 n = glm::normalize(normalMatrix * quad.vertices[0].normal);
        glm::vec3 toEye(eye.x - base.x, eye.y - base.y, 0.0f);
        const glm::vec3 expected = glm::length(toEye) > 1e-6f ? glm::normalize(toEye) : glm::vec3(0, -1, 0);
        CHECK(Near(n, expected));

        // Triângulos CCW vistos da câmera (face frontal com glCullFace(GL_BACK))
        bool frontFacing = true;
        for (std::size_t t = 0; t + 2 < quad.indices.size(); t += 3) {
            const glm::vec3& a = world[quad.indices[t]];
            const glm::vec3& b = world[quad.indices[t + 1]];
            const glm::vec3& c = world[quad.indices[t + 2]];
            const glm::vec3 faceDir = glm::cross(b - a, c - a);
            const glm::vec3 viewDir = glm::length(toEye) > 1e-6f ? eye - a : glm::vec3(0, -1, 0);
            frontFacing &= glm::dot(faceDir, viewDir) > 0.0f;
        }
        CHECK(frontFacing);
    }
}

// Inclinação para a câmera: lean 1 = perpendicular à visão; aresta de baixo no chão.
void TestBillboardLean()
{
    const MeshData quad = primitives::Plane(1.0f, 1.0f);
    if (quad.vertices.size() != 4) return;
    const glm::vec3 base(10.0f, 20.0f, 0.0f);
    const glm::vec2 size(30.0f, 40.0f);
    const glm::vec3 eye(60.0f, -80.0f, 150.0f);
    const glm::vec3 toEye = glm::normalize(eye - base);
    const glm::vec3 horizontal = glm::normalize(glm::vec3(toEye.x, toEye.y, 0.0f));
    const float elevation = std::atan2(eye.z - base.z, glm::length(glm::vec2(eye - base)));

    auto normalOf = [&](const glm::mat4& m) {
        return glm::normalize(glm::transpose(glm::inverse(glm::mat3(m))) * quad.vertices[0].normal);
    };
    auto worldOf = [&](const glm::mat4& m) {
        std::vector<glm::vec3> out;
        for (const Vertex& v : quad.vertices) out.push_back(glm::vec3(m * glm::vec4(v.position, 1.0f)));
        return out;
    };

    for (float lean : {0.0f, 0.25f, 0.6f, 1.0f}) {
        const glm::mat4 m = BillboardModel(base, size, eye, lean);
        const glm::vec3 n = normalOf(m);
        // A normal fica entre a horizontal e a direção da câmera, no ângulo lean * elevação
        const float angle = std::atan2(n.z, glm::length(glm::vec2(n)));
        CHECK(Near(angle, lean * elevation, 1e-3f));
        CHECK(glm::dot(glm::normalize(glm::vec2(n)), glm::vec2(horizontal)) > 0.9999f);

        const std::vector<glm::vec3> w = worldOf(m);
        bool bottomOnFloor = true, sizes = true;
        for (std::size_t i = 0; i < 4; ++i) {
            if (quad.vertices[i].uv.y < 0.5f) bottomOnFloor &= Near(w[i].z, base.z);
            else bottomOnFloor &= Near(w[i].z, base.z + size.y * std::cos(lean * elevation));
        }
        // Lados preservados: a inclinação é uma rotação
        sizes &= Near(glm::length(w[1] - w[0]), size.x) || Near(glm::length(w[1] - w[0]), size.y);
        sizes &= Near(glm::length(w[3] - w[0]), size.x) || Near(glm::length(w[3] - w[0]), size.y);
        CHECK(bottomOnFloor);
        CHECK(sizes);

        bool frontFacing = true;
        for (std::size_t t = 0; t + 2 < quad.indices.size(); t += 3) {
            const glm::vec3 face = glm::cross(w[quad.indices[t + 1]] - w[quad.indices[t]],
                                              w[quad.indices[t + 2]] - w[quad.indices[t]]);
            frontFacing &= glm::dot(face, eye - w[quad.indices[t]]) > 0.0f;
        }
        CHECK(frontFacing);
    }

    // lean 1: normal aponta direto para a câmera; fora de [0, 1] é limitado
    CHECK(Near(normalOf(BillboardModel(base, size, eye, 1.0f)), toEye));
    CHECK(Near(normalOf(BillboardModel(base, size, eye, 3.0f)), toEye));
    CHECK(Near(normalOf(BillboardModel(base, size, eye, -2.0f)), horizontal));
    // Padrão continua cilíndrico
    CHECK(Near(normalOf(BillboardModel(base, size, eye)), horizontal));
}

// Mira com deslocamento: o ponto cai exatamente no NDC pedido, sem rolagem.
void TestAimAt()
{
    const float fov = 45.0f;
    const glm::vec3 eyes[] = {{100.0f, -200.0f, 300.0f}, {500.0f, 400.0f, 120.0f}, {0.0f, 0.0f, 50.0f}};
    const glm::vec3 points[] = {{120.0f, 60.0f, 0.0f}, {-300.0f, 900.0f, 10.0f}, {40.0f, 10.0f, 0.0f}};
    const glm::vec2 ndcs[] = {{0.0f, 0.0f}, {-0.45f, 0.0f}, {-0.45f, -0.3f}, {0.5f, 0.6f}, {0.0f, -0.55f}};
    const float aspects[] = {0.6f, 1.0f, 4.0f / 3.0f, 16.0f / 9.0f};
    bool allHit = true, noRoll = true, inFront = true;
    float worst = 0.0f;
    for (const glm::vec3& eye : eyes) {
        for (const glm::vec3& point : points) {
            for (const glm::vec2& ndc : ndcs) {
                for (float aspect : aspects) {
                    const CameraPose pose = AimAt(eye, point, ndc, fov, aspect);
                    CHECK(Near(pose.eye, eye));
                    const glm::mat4 proj = glm::perspective(glm::radians(fov), aspect, 0.1f, 1e5f);
                    const glm::vec4 clip = proj * ViewMatrix(pose) * glm::vec4(point, 1.0f);
                    inFront &= clip.w > 0.0f;
                    const glm::vec2 got(clip.x / clip.w, clip.y / clip.w);
                    worst = std::max(worst, glm::length(got - ndc));
                    allHit &= glm::length(got - ndc) < 1e-3f;
                    // Sem rolagem: o eixo X da câmera é horizontal
                    const glm::mat4 view = ViewMatrix(pose);
                    const glm::vec3 right(view[0][0], view[1][0], view[2][0]);
                    noRoll &= std::fabs(right.z) < 1e-4f;
                }
            }
        }
    }
    if (!allHit) std::fprintf(stderr, "AimAt: maior erro de NDC %.5f\n", static_cast<double>(worst));
    CHECK(allHit);
    CHECK(noRoll);
    CHECK(inFront);

    // NDC (0, 0): mira direto no ponto
    const CameraPose straight = AimAt({0.0f, -100.0f, 100.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f}, fov, 1.5f);
    CHECK(Near(glm::normalize(straight.target - straight.eye), glm::normalize(glm::vec3(0.0f, 100.0f, -100.0f))));
}

void TestOrthoBounds()
{
    // Arena inteira, centralizada, sem distorção
    for (float aspect : {0.5f, 1.0f, 4.0f / 3.0f, 3.0f}) {
        const glm::vec2 arena(1024.0f, 768.0f);
        const glm::vec4 b = ArenaBounds(arena, aspect);
        CHECK(b.x <= 1e-3f && b.z <= 1e-3f && b.y >= arena.x - 1e-3f && b.w >= arena.y - 1e-3f);
        CHECK(Near((b.y - b.x) / (b.w - b.z), aspect, 1e-4f));
        CHECK(Near(b.x + b.y, arena.x) && Near(b.z + b.w, arena.y));
        // Justo: encosta na arena em pelo menos um eixo
        CHECK(Near(b.x, 0.0f) || Near(b.z, 0.0f));
    }

    // Foco: o ponto cai no NDC pedido, com a altura de vista pedida
    const glm::vec2 point(300.0f, 120.0f);
    for (const glm::vec2& ndc : {glm::vec2(0.0f), glm::vec2(-0.4f, -0.2f), glm::vec2(0.7f, 0.5f)}) {
        const glm::vec4 b = FocusBounds(point, 250.0f, 1.6f, ndc);
        CHECK(Near(b.w - b.z, 250.0f) && Near(b.y - b.x, 400.0f));
        const glm::vec4 p = glm::ortho(b.x, b.y, b.z, b.w, -1.0f, 1.0f) * glm::vec4(point, 0.0f, 1.0f);
        CHECK(Near(p.x, ndc.x, 1e-4f) && Near(p.y, ndc.y, 1e-4f));
    }
}

} // namespace

int main()
{
    TestOrbitPose();
    TestFitOverview();
    TestBillboard();
    TestBillboardLean();
    TestAimAt();
    TestOrthoBounds();
    return TestSummary("CameraRigTest");
}
