// RenderTests - opt-in GL render-regression. В ОТЛИЧИЕ от headless EngineTests/
// PhysicsTests этот таргет поднимает РЕАЛЬНЫЙ GLES3-контекст (скрытое GLFW-окно)
// и проверяет баги уровня GL-state, которые headless-логика поймать не может.
//
// Требует дисплей/GPU в runtime. На чисто-headless машине (нет дисплея) контекст
// не создаётся - тест gracefully SKIP'ается (vacuous pass, exit 0), а не падает,
// чтобы CI без дисплея не давал ложный failure.
//
// Запуск: cmake --build ... --target TestRender && bin/RenderTests.exe
// Exit code = число failures (0 = зелёное).

#include "TestHarness.h"

#include <Fire2D/Core/Log.h>
#include <Fire2D/Platform/Window.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Mesh.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/SpriteBatch.h>
#include <Fire2D/Graphics/Sprite.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Rect.h>

#include <cstdint>
#include <cstdio>
#include <memory>

namespace Test {
int g_Failures = 0;
int g_Checks   = 0;
}

using namespace Fire2D;

namespace {

// Регрессия masked depth-clear бага (commit 9e6600f): glClear(GL_DEPTH_BUFFER_BIT)
// гейтится через glDepthMask - если предыдущий проход оставил write-маску
// GL_FALSE (как UI/overlay-пасс в Scene::Render), очистка depth молча
// превращается в no-op, и opaque-3D накапливает stale-глубину.
//
// Воспроизведение целиком на RHI (без сырого GL в тесте):
//   1. Clear depth -> far (1.0). Маска по GL-дефолту GL_TRUE, очистка работает.
//   2. Seed: рисуем quad с ztest=Always, zwrite=ON -> depth = 0.5 (ortho z=0).
//   3. Имитируем UI-пасс: SetDepthState writeEnabled=false -> glDepthMask FALSE.
//   4. Clear(Color|Depth): color -> blue всегда; depth -> 1.0 (с фиксом) либо
//      остаётся 0.5 (без фикса, очистка замаскирована).
//   5. Final: рисуем тот же quad red с ztest=Less, zwrite=ON.
//        с фиксом:  0.5 < 1.0  -> проходит -> пиксель RED.
//        без фикса: 0.5 < 0.5  -> отвергнут -> пиксель остаётся BLUE.
//   6. Читаем центральный пиксель через RHI readback: RED = depth очистился.
void RunDepthClearTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("DepthClear");

    // Offscreen RGBA8 + depth RT - гоняет ровно тот же GLES3Device::Clear путь.
    RHI::RenderTargetDesc rtd;
    rtd.width = 64; rtd.height = 64;
    rtd.colorFormat = RHI::PixelFormat::RGBA8;
    rtd.hasDepth    = true;
    auto rt = device->CreateRenderTarget(rtd);
    CHECK(rt != nullptr);
    if (!rt) return;
    device->BindRenderTarget(rt.get());

    // Камера - чтобы u_ViewProj не был вырожденным. Ortho => quad z=0 проецируется
    // в depth 0.5 (< очищенной 1.0), что и нужно strict-less финальному проходу.
    BaseCamera cam(2.0f);
    cam.SetViewport(rtd.width, rtd.height);
    cam.MakeMain();

    // Большой quad (Vertex для vec3 Line-шейдера), покрывает центр RT.
    auto quad = Primitives::Quad(Math::Rect{ -10.0f, -10.0f, 20.0f, 20.0f },
                                   Color::Red());
    auto mat  = std::make_shared<Material>(BuiltinShaders::Line());
    mat->SetColor("_Tint", Color::White());

    // Line печёт zwrite off - поэтому depth-state ОБЯЗАТЕЛЬНО override'им ПОСЛЕ
    // Apply (BindPipeline применяет baked state, наш override идёт следом и
    // выигрывает - семантика SetDepthState: поверх текущего pipeline'а).
    auto drawQuad = [&](RHI::CompareOp cmp, bool zwrite) {
        mat->Apply();
        device->SetDepthState(RHI::DepthState{ /*test=*/true, /*write=*/zwrite, cmp });
        device->BindVertexBuffer(quad->VertexBuffer());
        if (quad->IsIndexed()) {
            device->BindIndexBuffer(quad->IndexBuffer(), quad->IndexFormat());
            device->DrawIndexed(quad->IndexCount());
        } else {
            device->Draw(quad->VertexCount());
        }
    };

    // 1. depth -> far.
    device->SetClearColor(Color{ 0.5f, 0.5f, 0.5f, 1.0f });
    device->SetDepthState(RHI::DepthState{ true, true, RHI::CompareOp::Always });
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

    // 2. seed depth -> 0.5.
    drawQuad(RHI::CompareOp::Always, /*zwrite=*/true);

    // 3. UI-пасс: оставляем glDepthMask GL_FALSE на входе в Clear.
    device->SetDepthState(RHI::DepthState{ false, false, RHI::CompareOp::Always });

    // 4. masked-clear surface.
    device->SetClearColor(Color{ 0.0f, 0.0f, 1.0f, 1.0f });
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

    // 5. strict-less red draw - проходит только если depth реально очистился.
    drawQuad(RHI::CompareOp::Less, /*zwrite=*/true);

    // 6. центральный пиксель: RED (фикс) / BLUE (баг).
    uint8_t px[4] = { 0, 0, 0, 0 };
    device->ReadPixelsRGBA8(rtd.width / 2, rtd.height / 2, 1, 1, px);
    CHECK_MSG(px[0] > 128 && px[2] < 128,
              "depth clear masked off by leftover glDepthMask(GL_FALSE) - red quad rejected");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}

// Регрессия IRenderDevice::BlitColor - ядро scene-color grab (refraction).
// Чистим src-RT в известный цвет, блитим в dst-RT, читаем dst - должно совпасть.
// Защищает копирующий примитив, на котором держится SceneColorGrab.
void RunSceneColorBlitTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("SceneColorBlit");

    RHI::RenderTargetDesc d;
    d.width = 32; d.height = 32;
    d.colorFormat = RHI::PixelFormat::RGBA8;
    d.hasDepth = false;
    auto src = device->CreateRenderTarget(d);
    auto dst = device->CreateRenderTarget(d);
    CHECK(src != nullptr && dst != nullptr);
    if (!src || !dst) return;

    // src -> известный цвет (200, 40, 120).
    device->BindRenderTarget(src.get());
    device->SetClearColor(Color{ 200.0f/255, 40.0f/255, 120.0f/255, 1.0f });
    device->Clear(RHI::ClearFlag_Color);

    // grab-копия src -> dst.
    device->BlitColor(src.get(), dst.get());

    // dst центр должен нести цвет src.
    device->BindRenderTarget(dst.get());
    uint8_t px[4] = { 0, 0, 0, 0 };
    device->ReadPixelsRGBA8(16, 16, 1, 1, px);
    CHECK_MSG(px[0] > 180 && px[0] < 220 && px[1] < 80 && px[2] > 90 && px[2] < 150,
              "BlitColor did not copy src color into dst");

    device->BindRenderTarget(nullptr);
}

// Спрайт - НАСТОЯЩАЯ world-space геометрия (Unity SpriteRenderer), а не screen-
// locked карточка. SpriteBatch строит угол = position + rotation*offset с реальным
// per-vertex Z; проекцию делает камера (u_ViewProj). Проверка под ПЕРСПЕКТИВНОЙ
// камерой: identity-спрайт накрывает off-center пиксель; yaw=90° делает quad
// edge-on (реальный 3D-поворот) → ширина коллапсирует → тот же пиксель = фон.
// Регрессия: если бы углы игнорировали поворот (плоский always), спрайт не
// сколлапсировал бы.
void RunSpriteWorldGeometryTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("SpriteWorldGeometry");

    RHI::RenderTargetDesc rtd;
    rtd.width = 64; rtd.height = 64;
    rtd.colorFormat = RHI::PixelFormat::RGBA8;
    rtd.hasDepth    = true;
    auto rt = device->CreateRenderTarget(rtd);
    CHECK(rt != nullptr);
    if (!rt) return;
    device->BindRenderTarget(rt.get());

    // Перспективная камера: смотрит на origin вдоль -Z с расстояния 5.
    BaseCamera cam(2.0f);
    cam.projectionType = BaseCamera::ProjectionType::Perspective;
    cam.fov        = 60.0f * 3.14159265f / 180.0f;
    cam.nearClipPlane = 0.1f;
    cam.farClipPlane  = 100.0f;
    cam.position3D = { 0.0f, 0.0f, 5.0f };
    cam.forward    = { 0.0f, 0.0f, -1.0f };
    cam.up         = { 0.0f, 1.0f, 0.0f };
    cam.SetViewport(rtd.width, rtd.height);
    cam.MakeMain();

    auto white = Texture::White();
    auto drawSprite = [&](const Math::Quat& rot) {
        device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        SpriteBatch batch(16);
        batch.Begin();
        Sprite s;
        s.texture  = white;
        s.position = { 0.0f, 0.0f, 0.0f };
        s.size     = { 3.0f, 3.0f };       // на расстоянии 5 покрывает ~центр ±52%
        s.color    = Color::White();
        s.rotation = rot;
        batch.Draw(s);
        batch.End();
    };
    auto redAt = [&](int x, int y) -> uint8_t {
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return p[0];
    };

    const int cx = rtd.width / 2, cy = rtd.height / 2;

    // 1. Identity: широкий quad накрывает off-center пиксель (cx+12).
    drawSprite(Math::Quat::Identity());
    CHECK_MSG(redAt(cx + 12, cy) > 128,
              "identity sprite should cover an off-center pixel under perspective camera");

    // 2. Yaw 90deg: настоящая 3D-геометрия → edge-on → ширина ~0 → off-center фон.
    drawSprite(Math::Quat::FromAxisAngle(Math::Vec3{ 0.0f, 1.0f, 0.0f }, 1.5707963f));
    CHECK_MSG(redAt(cx + 12, cy) < 128,
              "yaw=90 sprite must collapse edge-on (real world-space geometry, not screen-locked)");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}

// MeshRenderer respects its GameObject transform via u_Model (EngineConstants,
// per-draw MODEL matrix). Built-in Mesh shader умножает позицию на u_Model.
// Проверка: квад с identity-model накрывает центр; с translation +2 по X (за
// пределы ortho view-size 2) уезжает -> центр = фон. Регрессия: если u_Model не
// доходит до шейдера, квад остался бы в центре в обоих случаях.
void RunMeshModelMatrixTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("MeshModelMatrix");

    RHI::RenderTargetDesc rtd;
    rtd.width = 64; rtd.height = 64;
    rtd.colorFormat = RHI::PixelFormat::RGBA8;
    rtd.hasDepth    = true;
    auto rt = device->CreateRenderTarget(rtd);
    CHECK(rt != nullptr);
    if (!rt) return;
    device->BindRenderTarget(rt.get());

    BaseCamera cam(2.0f);   // ortho, view height 2 -> мир y in [-1,1]
    cam.SetViewport(rtd.width, rtd.height);
    cam.MakeMain();

    auto mesh = Primitives::Quad(Math::Rect{ -0.5f, -0.5f, 1.0f, 1.0f }, Color::White());
    auto mat  = std::make_shared<Material>(BuiltinShaders::Mesh());
    mat->SetColor("_Tint", Color::White());

    auto drawAt = [&](const Math::Mat4& model) {
        device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        SetModelMatrix(model);            // движок пишет в EngineConstants.u_Model на Bind
        mesh->Draw(*mat);
        SetModelMatrix(Math::Mat4::Identity());
    };
    auto redAt = [&](int x, int y) -> uint8_t {
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return p[0];
    };
    const int cx = rtd.width / 2, cy = rtd.height / 2;

    // identity model → квад в origin → центр накрыт.
    drawAt(Math::Mat4::Identity());
    CHECK_MSG(redAt(cx, cy) > 128, "mesh at identity u_Model should cover center");

    // translate +2 по X → квад уезжает за вид → центр = фон (u_Model применился).
    drawAt(Math::Mat4::Translation(Math::Vec3{ 2.0f, 0.0f, 0.0f }));
    CHECK_MSG(redAt(cx, cy) < 128, "u_Model translation must move the mesh off-center");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}

} // namespace

// Clip-convention wiring with a REAL device present. EngineTests proves the
// null-device fallback (-> GL); here we prove the camera actually consults the
// device, and that the GLES3 backend reports the GL convention ([-1,1]).
void RunClipConventionWiringTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("ClipConventionWiring");

    // GLES3/WebGL2 has no glClipControl -> always [-1,1].
    CHECK(device->ClipSpaceDepthZeroToOne() == false);

    // Camera (CurrentDevice == this GLES3 device) must produce the GL ortho
    // Z-row, i.e. it read ClipSpaceDepthZeroToOne() == false off the device.
    BaseCamera cam(10.0f);
    cam.SetViewport(64, 64);
    Math::Mat4 P = cam.Projection();
    const float n = cam.nearClipPlane, f = cam.farClipPlane;
    CHECK_NEAR(P(2, 2), -2.0f / (f - n), 1e-6);
    CHECK_NEAR(P(3, 2), -(f + n) / (f - n), 1e-6);
}

int main(int, char**) {
    SetLogLevel(LogLevel::Off);

    WindowDesc desc;
    desc.title     = "Fire2D RenderTests";
    desc.width     = 64;
    desc.height    = 64;
    desc.vsync     = false;
    desc.resizable = false;
    auto window = std::make_unique<Window>(desc);
    if (!window->Native()) {
        std::printf("[SKIP] no GL context (headless?) - render tests skipped\n");
        return 0;  // vacuous pass - CI без дисплея не должен давать ложный fail
    }

    auto device = RHI::CreateDevice();
    if (!device || !device->Initialize(Window::GLProcLoader())) {
        std::printf("[SKIP] device init failed - render tests skipped\n");
        return 0;
    }
    Graphics::SetCurrentDevice(device.get());

    RunDepthClearTest(device.get());
    RunSceneColorBlitTest(device.get());
    RunSpriteWorldGeometryTest(device.get());
    RunMeshModelMatrixTest(device.get());
    RunClipConventionWiringTest(device.get());

    // Teardown: GPU-ресурсы (rt/mesh/material) уже умерли в RunDepthClearTest
    // пока контекст жив; теперь снимаем device-current, гасим device, потом окно.
    Graphics::SetCurrentDevice(nullptr);
    device->Shutdown();
    device.reset();
    window.reset();

    std::printf("\n%s: %d/%d checks passed, %d failed\n",
                Test::g_Failures ? "RESULT" : "ALL PASS",
                Test::g_Checks - Test::g_Failures, Test::g_Checks, Test::g_Failures);
    return Test::g_Failures;
}
