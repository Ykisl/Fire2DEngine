// Трассировка лучей (DXR) на реальном устройстве: сцена из мешей ->
// RayTracingAccelerationStructure -> RayTracingShader::Dispatch в RWTexture2D ->
// readback. Шейдеры - tests/RenderTests/raytracing/*.raytrace (Fire2DShaderc,
// встроены в exe). Без аппаратной трассировки (GL, видеокарта без DXR)
// проверяется только запасной путь: Dispatch ничего не делает и честно
// возвращает false.

#include "TestHarness.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Mesh.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h>
#include <Fire2D/Graphics/RayTracing/RayTracingShader.h>
#include <Fire2D/IO/Shader/RayTracingShaderSerialization.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Rect.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace Fire2D::Shading {
extern const std::uint8_t kRayTracingShader_RtBasic[];
extern const std::size_t  kRayTracingShader_RtBasic_Size;
extern const std::uint8_t kRayTracingShader_RtSurface[];
extern const std::size_t  kRayTracingShader_RtSurface_Size;
extern const std::uint8_t kRayTracingShader_RtShadow[];
extern const std::size_t  kRayTracingShader_RtShadow_Size;
}

using namespace Fire2D;
using namespace Fire2D::Graphics;
using namespace Fire2D::Math;

namespace {

// Встроенный .frt-массив -> шейдер.
std::shared_ptr<RayTracingShader> RtShaderFromBlob(const uint8_t* blob, std::size_t size) {
    IO::RayTracingShaderData data;
    if (!IO::ReadRayTracingShaderData(blob, size, data)) return nullptr;
    return RayTracingShader::Create(std::move(data));
}

constexpr uint32_t kSize = 32;

struct Rgba { int r, g, b, a; };

std::shared_ptr<RenderTexture> Output() {
    RenderTextureOptions o;
    o.colorFormat = RHI::PixelFormat::RGBA8;
    o.randomWrite = true;
    o.debugName   = "RayTracingTestOutput";
    return RenderTexture::Create(kSize, kSize, o);
}

// Пиксель (x, y) от левого верхнего угла кадра.
Rgba At(const PixelReadback& r, uint32_t x, uint32_t y) {
    if (!r.ok || x >= r.width || y >= r.height) return { -1, -1, -1, -1 };
    const uint8_t* p = &r.pixels[(std::size_t(y) * r.width + x) * 4];
    return { p[0], p[1], p[2], p[3] };
}

bool Near(Rgba c, int r, int g, int b, int tol = 6) {
    return std::abs(c.r - r) <= tol && std::abs(c.g - g) <= tol && std::abs(c.b - b) <= tol;
}

std::string Str(Rgba c) {
    return "(" + std::to_string(c.r) + ", " + std::to_string(c.g) + ", " + std::to_string(c.b) + ", " +
           std::to_string(c.a) + ")";
}

std::shared_ptr<Mesh> UnitQuad() {
    return std::shared_ptr<Mesh>(Primitives::Quad(Rect{ -0.5f, -0.5f, 1.0f, 1.0f }, Color::White()));
}

std::shared_ptr<Material> Tinted(Color c) {
    auto m = std::make_shared<Material>(BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", c);
    return m;
}

// Ортокамера на весь квадрат [-1, 1] x [-1, 1], смотрит вдоль -Z.
struct OrthoCamera : BaseCamera {
    OrthoCamera() : BaseCamera(2.0f) { SetViewport(kSize, kSize); }
};

void RunSupportTest(RHI::IRenderDevice* device) {
    Test::Suite suite("RayTracing/Support");
    const bool supported = device->IsFeatureSupported(RHI::DeviceFeature::RayTracing);
    CHECK(IsFeatureSupported(RHI::DeviceFeature::RayTracing) == supported);
    auto shader = RtShaderFromBlob(Shading::kRayTracingShader_RtBasic, Shading::kRayTracingShader_RtBasic_Size);
    CHECK(shader != nullptr);
    if (!shader) return;
    CHECK(shader->Asset().rayGeneration.size() == 1 && shader->Asset().miss.size() == 1);
    CHECK(shader->Asset().hitGroups.size() == 1 && shader->Asset().hitGroups[0].closestHit == "Hit");
    CHECK(shader->IsSupported() == supported);
    if (supported) return;
    // Запасной путь: ничего не запускается, ничего не падает.
    RayTracingAccelerationStructure scene;
    scene.AddInstance(UnitQuad(), {}, Mat4::Identity());
    scene.Build();
    CHECK(!scene.IsBuilt());
    auto out = Output();
    shader->SetTexture("_Output", out);
    const OrthoCamera cam;
    CHECK_MSG(!shader->Dispatch("Raygen", kSize, kSize, 1, &cam), "Dispatch must report false without ray tracing");
}

// Ориентация выхода (строка 0 - верх), лицевая сторона, InstanceID, направление луча.
void RunBasicTest() {
    Test::Suite suite("RayTracing/Basic");
    auto shader = RtShaderFromBlob(Shading::kRayTracingShader_RtBasic, Shading::kRayTracingShader_RtBasic_Size);
    auto out    = Output();
    CHECK(shader && out);
    if (!shader || !out) return;

    auto quad = UnitQuad();
    RayTracingAccelerationStructure scene;
    RayTracingInstanceSettings a;  a.id = 10;
    RayTracingInstanceSettings b;  b.id = 20;
    scene.AddInstance(quad, {}, Mat4::Translation(Vec3{ -0.5f, 0.5f, 0.0f }), a);   // левый верхний квадрант
    scene.AddInstance(quad, {}, Mat4::Translation(Vec3{ 0.5f, -0.5f, 0.0f }), b);   // правый нижний
    scene.Build();
    CHECK(scene.IsBuilt() && scene.BuiltInstanceCount() == 2);

    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
    shader->SetTexture("_Output", out);
    const OrthoCamera cam;
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    const PixelReadback r = out->ReadPixels();
    CHECK(r.ok);

    const Rgba tl = At(r, 8, 8), tr = At(r, 24, 8), bl = At(r, 8, 24), br = At(r, 24, 24);
    CHECK_MSG(Near(tl, 255, 10, 0), ("top-left must hit instance 10 front face, got " + Str(tl)).c_str());
    CHECK_MSG(Near(br, 255, 20, 0), ("bottom-right must hit instance 20 front face, got " + Str(br)).c_str());
    CHECK_MSG(Near(tr, 0, 0, 255), ("top-right must miss, got " + Str(tr)).c_str());
    CHECK_MSG(Near(bl, 0, 0, 255), ("bottom-left must miss, got " + Str(bl)).c_str());
    CHECK_MSG(tl.a == 255, ("camera rays must go along -Z, got alpha " + std::to_string(tl.a)).c_str());

    // Перспективная камера: тот же квадрат в центре виден посередине кадра.
    RayTracingAccelerationStructure center;
    center.AddInstance(quad, {}, Mat4::Identity(), a);
    center.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", center);
    BaseCamera persp;
    persp.SetPerspective(60.0f, 0.1f, 100.0f);
    persp.SetViewport(kSize, kSize);
    persp.SetPosition(Vec3{ 0.0f, 0.0f, 3.0f });
    CHECK(shader->Dispatch("", kSize, kSize, 1, &persp));
    const PixelReadback p = out->ReadPixels();
    CHECK_MSG(Near(At(p, 16, 16), 255, 10, 0), ("perspective: center must hit, got " + Str(At(p, 16, 16))).c_str());
    CHECK_MSG(Near(At(p, 2, 2), 0, 0, 255), ("perspective: corner must miss, got " + Str(At(p, 2, 2))).c_str());

    // Пересборка: экземпляр переехал - новая картинка в тот же кадр.
    center.ClearInstances();
    center.AddInstance(quad, {}, Mat4::Translation(Vec3{ 3.0f, 0.0f, 0.0f }), a);
    center.Build();
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &persp));
    CHECK_MSG(Near(At(out->ReadPixels(), 16, 16), 0, 0, 255), "moved instance: center must miss after rebuild");
}

// GetHitSurface: материал, нормаль (с поворотом экземпляра), UV + глобальные переменные.
void RunSurfaceTest() {
    Test::Suite suite("RayTracing/HitSurface");
    auto shader = RtShaderFromBlob(Shading::kRayTracingShader_RtSurface, Shading::kRayTracingShader_RtSurface_Size);
    auto out    = Output();
    CHECK(shader && out);
    if (!shader || !out) return;
    const OrthoCamera cam;
    shader->SetTexture("_Output", out);
    shader->SetColor("_Background", Color{ 1.0f, 0.0f, 0.0f, 1.0f });
    shader->SetFloat("_Scale", 0.5f);
    shader->SetMatrix("_Transform", Mat4::Translation(Vec3{ 0.0f, 0.0f, 1.0f }));   // b += 1

    // Материалы: левая половина - зелёный, правая - синий; промах - (1,0,1)*0.5.
    auto quad = UnitQuad();
    RayTracingAccelerationStructure scene;
    scene.AddInstance(quad, { Tinted(Color{ 0, 1, 0, 1 }) }, Mat4::Translation(Vec3{ -0.5f, 0.0f, 0.0f }));
    scene.AddInstance(quad, { Tinted(Color{ 0, 0, 1, 1 }) }, Mat4::Translation(Vec3{ 0.5f, 0.0f, 0.0f }));
    scene.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
    shader->SetInt("_Mode", 0);
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    PixelReadback r = out->ReadPixels();
    CHECK_MSG(Near(At(r, 8, 16), 0, 255, 0), ("left material must be green, got " + Str(At(r, 8, 16))).c_str());
    CHECK_MSG(Near(At(r, 24, 16), 0, 0, 255), ("right material must be blue, got " + Str(At(r, 24, 16))).c_str());
    CHECK_MSG(Near(At(r, 16, 2), 128, 0, 128), ("miss: SetColor/SetFloat/SetMatrix, got " + Str(At(r, 16, 2))).c_str());

    // UV квадрата на весь кадр: u растёт вправо, v вниз (D3D12), оба треугольника.
    RayTracingAccelerationStructure full;
    full.AddInstance(quad, {}, Mat4::Scale(Vec3{ 2.0f, 2.0f, 1.0f }));
    full.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", full);
    shader->SetInt("_Mode", 2);
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    r = out->ReadPixels();
    bool uvOk = true;
    for (uint32_t y : { 4u, 27u })
        for (uint32_t x : { 4u, 27u }) {
            const Rgba c = At(r, x, y);
            const int u = int(std::lround((x + 0.5) / kSize * 255.0));
            const int v = int(std::lround((y + 0.5) / kSize * 255.0));
            if (std::abs(c.r - u) > 4 || std::abs(c.g - v) > 4) uvOk = false;
        }
    CHECK_MSG(uvOk, ("UV must interpolate across both triangles (16-bit indices), got " + Str(At(r, 4, 4)) + " " +
                     Str(At(r, 27, 27))).c_str());

    // Нормаль: грань +X куба, повёрнутого на -90 по Y, смотрит на камеру (+Z).
    RayTracingAccelerationStructure cube;
    cube.AddInstance(Primitives::LitCube(Vec3{ 0.5f, 0.5f, 0.5f }, Color::White()), {},
                     Quat::AngleAxis(-90.0f, Vec3{ 0, 1, 0 }).ToMat4());
    cube.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", cube);
    shader->SetInt("_Mode", 1);
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    r = out->ReadPixels();
    CHECK_MSG(Near(At(r, 16, 16), 128, 128, 255), ("world normal must be +Z, got " + Str(At(r, 16, 16))).c_str());

    // Базовая текстура материала (_MainTex) через _RayTracingTextures.
    const uint8_t texels[] = { 255, 0, 0, 255,   0, 255, 0, 255,
                               0, 0, 255, 255,   255, 255, 255, 255 };
    auto tex = Texture::FromPixels(texels, 2, 2, RHI::PixelFormat::RGBA8);
    auto textured = Tinted(Color::White());
    textured->SetTexture("_MainTex", tex);
    RayTracingAccelerationStructure texturedScene;
    texturedScene.AddInstance(quad, { textured }, Mat4::Scale(Vec3{ 2.0f, 2.0f, 1.0f }));
    texturedScene.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", texturedScene);
    shader->SetInt("_Mode", 0);
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    r = out->ReadPixels();
    // Пиксель 8 - uv 0.266, не центр текселя: билинейная выборка подмешивает ~6% соседей.
    CHECK_MSG(Near(At(r, 8, 8), 255, 0, 0, 24) && Near(At(r, 24, 8), 0, 255, 0, 24) &&
              Near(At(r, 8, 24), 0, 0, 255, 24) && Near(At(r, 24, 24), 255, 255, 255, 24),
              ("base map texels must land in their quadrants, got " + Str(At(r, 8, 8)) + Str(At(r, 24, 8)) +
               Str(At(r, 8, 24)) + Str(At(r, 24, 24))).c_str());
}

// Теневой луч из closest-hit (рекурсия 2), второй miss, SKIP_CLOSEST_HIT_SHADER.
void RunShadowTest() {
    Test::Suite suite("RayTracing/Shadows");
    auto shader = RtShaderFromBlob(Shading::kRayTracingShader_RtShadow, Shading::kRayTracingShader_RtShadow_Size);
    auto out    = Output();
    CHECK(shader && out);
    if (!shader || !out) return;
    CHECK(shader->MaxRecursionDepth() == 2);

    // Пол на весь кадр (z = 0, белый), заслонка 0.5 x 0.5 в центре (z = 1, зелёная).
    // Свет вдоль (1, 0, 1): тень заслонки на полу - x в [-1.25, -0.75], |y| < 0.25.
    auto quad = UnitQuad();
    RayTracingAccelerationStructure scene;
    scene.AddInstance(quad, { Tinted(Color::White()) }, Mat4::Scale(Vec3{ 2.0f, 2.0f, 1.0f }));
    scene.AddInstance(quad, { Tinted(Color{ 0, 1, 0, 1 }) },
                      Mat4::Translation(Vec3{ 0.0f, 0.0f, 1.0f }) * Mat4::Scale(Vec3{ 0.5f, 0.5f, 1.0f }));
    scene.Build();
    shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
    shader->SetTexture("_Output", out);
    shader->SetVector("_LightDir", Vec4{ 0.70710678f, 0.0f, 0.70710678f, 0.0f });
    const OrthoCamera cam;
    CHECK(shader->Dispatch("Raygen", kSize, kSize, 1, &cam));
    const PixelReadback r = out->ReadPixels();
    // Пиксель 1 по x - мир x = -0.906 (тень), 16 - центр (заслонка), 26 - x = 0.656 (свет).
    CHECK_MSG(Near(At(r, 1, 16), 64, 64, 64, 8), ("floor in the occluder's shadow must be dark, got " + Str(At(r, 1, 16))).c_str());
    CHECK_MSG(Near(At(r, 26, 16), 255, 255, 255), ("lit floor must be white, got " + Str(At(r, 26, 16))).c_str());
    CHECK_MSG(Near(At(r, 1, 3), 255, 255, 255), ("floor above the shadow must be lit, got " + Str(At(r, 1, 3))).c_str());
    CHECK_MSG(Near(At(r, 16, 16), 0, 255, 0), ("occluder must be green and lit, got " + Str(At(r, 16, 16))).c_str());
}

} // namespace

void RunRayTracingTests(RHI::IRenderDevice* device) {
    RunSupportTest(device);
    if (!device->IsFeatureSupported(RHI::DeviceFeature::RayTracing)) {
        std::printf("  [RayTracing] hardware ray tracing not available on this device - scene tests skipped\n");
        return;
    }
    RunBasicTest();
    RunSurfaceTest();
    RunShadowTest();
    SetMainCamera(nullptr);
}
