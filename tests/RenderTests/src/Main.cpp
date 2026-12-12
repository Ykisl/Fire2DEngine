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
#include "CrashReport.h"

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
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/PostProcess/PostProcessStack.h>
#include <Fire2D/Graphics/PostProcess/PostFxMask.h>
#include <Fire2D/Graphics/SceneColorGrab.h>
#include <Fire2D/Graphics/DepthGrab.h>
#include <Fire2D/Render/RenderPipeline.h>
#include <Fire2D/Render/IRenderHost.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Graphics/RenderLayerMask.h>
#include <Fire2D/IO/Image/PngDecode.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Rect.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

namespace Test {
int g_Failures = 0;
int g_Checks   = 0;
}

// LightingTests.cpp - SimpleLit + Light + .fmesh-модели.
void RunLightingTests(Fire2D::RHI::IRenderDevice* device);
void RunShadowTests(Fire2D::RHI::IRenderDevice* device);
void RunAmbientOcclusionTests(Fire2D::RHI::IRenderDevice* device);
void RunShaderPassTests(Fire2D::RHI::IRenderDevice* device);
void RunUnlitTests(Fire2D::RHI::IRenderDevice* device);
void RunPbrTests(Fire2D::RHI::IRenderDevice* device);
void RunHdrTests(Fire2D::RHI::IRenderDevice* device);
void RunReflectionTests(Fire2D::RHI::IRenderDevice* device);
void RunVolumetricFogTests(Fire2D::RHI::IRenderDevice* device);
void RunLensFlareTests(Fire2D::RHI::IRenderDevice* device);
void RunTextureCompressionTests(Fire2D::RHI::IRenderDevice* device);
void RunSkinnedMeshTests(Fire2D::RHI::IRenderDevice* device);
// TextTests.cpp - шрифты .fnt v3, вёрстка, мировой TextRenderer, UI Text.
void RunTextTests(Fire2D::RHI::IRenderDevice* device);
void RunDebugDrawTests(Fire2D::RHI::IRenderDevice* device);
void RunCullingTests(Fire2D::RHI::IRenderDevice* device);
// RayTracingTests.cpp - DXR: сцена, GetHitSurface, тени, запасной путь.
void RunRayTracingTests(Fire2D::RHI::IRenderDevice* device);
// DeviceFeatureTests.cpp - IsFeatureSupported совпадает с поведением устройства.
void RunDeviceFeatureTests(Fire2D::RHI::IRenderDevice* device);
void RunAsyncManifestTests(Fire2D::RHI::IRenderDevice* device);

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

// Blend EQUATION (glBlendEquationSeparate) реально доходит до фреймбуфера через
// RHI->GL путь (GLES3Device::ApplyBlendState). До добавления `blendop` в .shader
// неАдд-операции (Min/Max/Sub/RevSub) были недостижимы из шейдеров и НИКОГДА не
// проверялись эмпирически - этот тест закрывает дыру (документированный риск №1
// "render output undertested").
//
// Метод: фактор-пара One/One выводит чистую операцию из формулы blend'а
//   result = op(SRC * 1, DST * 1).
// Чистим RT в DST, рисуем большой quad с SRC (vertex color Line-шейдера), ПОСЛЕ
// mat->Apply() override'им blend-state (как в RunDepthClearTest для depth), читаем
// центр. Каждая операция даёт РАЗЛИЧНЫЙ пиксель: если маппинг сломан и застрял на
// Add, результат отличался бы (Add(SRC,DST) клампится в high), тест ловит регрессию.
//
// alpha=1 везде -> premultiply no-op; RGBA8 RT линеен 8-бит (без sRGB OETF) ->
// clear/vertex значения мапятся в байты 1:1 (подтверждает RunSceneColorBlitTest).
void RunBlendOpTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("BlendOp");

    RHI::RenderTargetDesc rtd;
    rtd.width = 32; rtd.height = 32;
    rtd.colorFormat = RHI::PixelFormat::RGBA8;
    rtd.hasDepth    = false;
    auto rt = device->CreateRenderTarget(rtd);
    CHECK(rt != nullptr);
    if (!rt) return;
    device->BindRenderTarget(rt.get());

    // Камера - чтобы u_ViewProj не был вырожденным. Ortho => quad z=0 в кадре.
    BaseCamera cam(2.0f);
    cam.SetViewport(rtd.width, rtd.height);
    cam.MakeMain();

    // DST = (0.50, 0.50, 0.50) -> ~128 в каждом канале; SRC = (0.75, 0.25, 0.50) ->
    // ~(191, 64, 128). SRC несёт vertex color quad'а (Line-frag = color*_Tint*tex,
    // при _Tint=white и _MainTex=white default = чистый vertex color).
    const Color dstColor{ 0.50f, 0.50f, 0.50f, 1.0f };
    const Color srcColor{ 0.75f, 0.25f, 0.50f, 1.0f };

    // Большой quad перекрывает центр RT. Vertex color = SRC.
    auto quad = Primitives::Quad(Math::Rect{ -10.0f, -10.0f, 20.0f, 20.0f }, srcColor);
    auto mat  = std::make_shared<Material>(BuiltinShaders::Line());
    mat->SetColor("_Tint", Color::White());

    // op -> ожидаемый центральный пиксель (RGB, 8-бит) при факторах One/One.
    struct Case { const char* name; RHI::BlendOp op;
                  uint8_t er, eg, eb; };
    const Case cases[] = {
        // Min  -> min(SRC, DST) = (128,  64, 128)
        { "Min",             RHI::BlendOp::Min,             128,  64, 128 },
        // Max  -> max(SRC, DST) = (191, 128, 128)
        { "Max",             RHI::BlendOp::Max,             191, 128, 128 },
        // ReverseSubtract -> dst - src, clamp>=0 = (0, 64, 0)
        { "ReverseSubtract", RHI::BlendOp::ReverseSubtract,   0,  64,   0 },
        // Subtract        -> src - dst, clamp>=0 = (64,  0, 0)
        { "Subtract",        RHI::BlendOp::Subtract,         64,   0,   0 },
    };

    for (const auto& c : cases) {
        // 1. Чистим RT в DST.
        device->SetClearColor(dstColor);
        device->Clear(RHI::ClearFlag_Color);

        // 2. Рисуем SRC-quad. Line печёт blend SrcAlpha/OneMinusSrcAlpha - поэтому
        //    blend-state ОБЯЗАТЕЛЬНО override'им ПОСЛЕ Apply (BindPipeline ставит
        //    baked state, наш override идёт следом и выигрывает - семантика
        //    SetBlendState: поверх текущего pipeline'а). Факторы One/One выводят
        //    чистую операцию: result = op(SRC, DST).
        mat->Apply();
        device->SetBlendState(RHI::BlendState{
            /*enabled=*/true,
            /*srcColor=*/RHI::BlendFactor::One, /*dstColor=*/RHI::BlendFactor::One,
            /*opColor=*/c.op,
            /*srcAlpha=*/RHI::BlendFactor::One, /*dstAlpha=*/RHI::BlendFactor::One,
            /*opAlpha=*/c.op });
        device->BindVertexBuffer(quad->VertexBuffer());
        if (quad->IsIndexed()) {
            device->BindIndexBuffer(quad->IndexBuffer(), quad->IndexFormat());
            device->DrawIndexed(quad->IndexCount());
        } else {
            device->Draw(quad->VertexCount());
        }

        // 3. Центральный пиксель: op(SRC, DST), допуск +-8.
        uint8_t px[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(rtd.width / 2, rtd.height / 2, 1, 1, px);
        const int dr = (int)px[0] - (int)c.er;
        const int dg = (int)px[1] - (int)c.eg;
        const int db = (int)px[2] - (int)c.eb;
        char msg[160];
        std::snprintf(msg, sizeof(msg),
                      "blendop %s: got (%d,%d,%d) expected (%d,%d,%d) +-8",
                      c.name, px[0], px[1], px[2], c.er, c.eg, c.eb);
        CHECK_MSG(dr >= -8 && dr <= 8 && dg >= -8 && dg <= 8 && db >= -8 && db <= 8, msg);
    }

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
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
    cam.SetPosition(Math::Vec3{ 0.0f, 0.0f, 5.0f });   // поворот Identity: вдоль -Z, верх +Y
    cam.SetViewport(rtd.width, rtd.height);
    cam.MakeMain();

    auto white = Texture::White();
    auto drawSprite = [&](const Math::Quat& rot) {
        device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        SpriteBatch batch(16);
        batch.Begin();
        Graphics::Sprite s;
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

    auto mesh = Primitives::LitQuad({ 1.0f, 1.0f }, Color::White());
    auto mat  = std::make_shared<Material>(BuiltinShaders::Unlit());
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

// RenderTexture sampled via SpriteBatch must PRESERVE orientation (the Y-flip XOR
// landmine, Tier 0). An RT color attachment is rendered in native GPU orientation
// (GL bottom-up) and is NOT flipped on upload; if SpriteBatch flipped it like an
// ordinary texture, an RT shown on a SpriteRenderer / UI Image would appear
// upside-down on GL (correct on a top-left backend - the worst kind of bug).
// Convention-independent differential test: render a top/bottom-asymmetric pattern
// into RT_A and read it back directly (reference orientation). Then draw
// RT_A->AsTexture() as a fullscreen sprite into RT_B and read THAT back. A correct
// round-trip reproduces the same orientation; a missing/extra flip mirrors it
// vertically -> mismatch. Both reads use the same readback convention, so the test
// does not depend on glReadPixels' Y origin.
void RunRenderTextureOrientationTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderTextureOrientation");

    const uint32_t W = 32, H = 32;
    auto rtA = RenderTexture::Create(W, H);
    auto rtB = RenderTexture::Create(W, H);
    CHECK(rtA != nullptr && rtB != nullptr);
    if (!rtA || !rtB) return;

    BaseCamera cam(2.0f);   // ortho, view height 2 -> world y in [-1, 1]
    cam.SetViewport(W, H);
    cam.MakeMain();

    auto redAt = [&](int x, int y) -> uint8_t {
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return p[0];
    };
    const int cx  = (int)W / 2;
    const int yHi = (int)H * 3 / 4;   // upper region (pixel space)
    const int yLo = (int)H / 4;       // lower region

    // Stage 1: red in the world-TOP half of RT_A; read back directly = reference.
    device->BindRenderTarget(rtA->Handle());
    device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
    device->Clear(RHI::ClearFlag_Color);
    {
        SpriteBatch batch(16);
        batch.Begin();
        Graphics::Sprite s;
        s.texture  = Texture::White();
        s.position = { 0.0f, 0.5f, 0.0f };   // world-top (y > 0)
        s.size     = { 2.0f, 1.0f };         // covers world y in [0, 1]
        s.color    = Color::Red();
        batch.Draw(s);
        batch.End();
    }
    const bool aHi = redAt(cx, yHi) > 128;
    const bool aLo = redAt(cx, yLo) > 128;
    CHECK_MSG(aHi != aLo, "RT_A must have a top/bottom asymmetry for the orientation test");

    // Stage 2: show RT_A as a fullscreen sprite into RT_B (how SpriteRenderer / UI
    // Image would display an RT). AsTexture() is the framebuffer-origin view = fix.
    device->BindRenderTarget(rtB->Handle());
    device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
    device->Clear(RHI::ClearFlag_Color);
    {
        SpriteBatch batch(16);
        batch.Begin();
        Graphics::Sprite s;
        s.texture  = rtA->AsTexture();
        s.position = { 0.0f, 0.0f, 0.0f };
        s.size     = { 2.0f, 2.0f };         // full view
        s.color    = Color::White();
        batch.Draw(s);
        batch.End();
    }
    const bool bHi = redAt(cx, yHi) > 128;
    const bool bLo = redAt(cx, yLo) > 128;

    CHECK_MSG(bHi == aHi && bLo == aLo,
              "RenderTexture shown via SpriteBatch is vertically flipped (Y-flip XOR wrong)");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}

// RenderTexture CPU readback (Tier 1): basic round-trip, MSAA resolve-FBO read
// (MF1 - reading the multisample FBO directly would be GL_INVALID_OPERATION), and
// the float-format reject (MF3). PixelReadback is RGBA8 top-down.
void RunRenderTextureReadbackTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderTextureReadback");

    // Basic readback + ToTexture round-trip.
    {
        auto rt = RenderTexture::Create(8, 8);
        CHECK(rt != nullptr);
        if (rt) {
            device->BindRenderTarget(rt->Handle());
            device->SetClearColor(Color{ 50.0f/255, 150.0f/255, 250.0f/255, 1.0f });
            device->Clear(RHI::ClearFlag_Color);
            device->BindRenderTarget(nullptr);

            PixelReadback r = rt->ReadPixels();
            CHECK(r.ok && r.width == 8 && r.height == 8
                  && r.pixels.size() == 8u * 8u * 4u);
            const size_t c = (4 * 8 + 4) * 4;   // center pixel
            CHECK_MSG(r.ok
                      && r.pixels[c+0] >= 46 && r.pixels[c+0] <= 54
                      && r.pixels[c+1] >= 146 && r.pixels[c+1] <= 154
                      && r.pixels[c+2] >= 246 && r.pixels[c+2] <= 254,
                      "ReadPixels did not return the cleared color");
            auto tex = r.ToTexture();
            CHECK(tex != nullptr && tex->Width() == 8 && tex->Height() == 8);
        }
    }

    // MSAA readback (MF1): ReadPixels must read the RESOLVE fbo, not the
    // multisample fbo (glReadPixels on multisample = GL_INVALID_OPERATION).
    {
        RenderTextureOptions o; o.sampleCount = 4;
        auto rt = RenderTexture::Create(8, 8, o);
        if (rt && rt->SampleCount() > 1) {
            device->BindRenderTarget(rt->Handle());
            device->SetClearColor(Color{ 1.0f, 0.0f, 0.0f, 1.0f });
            device->Clear(RHI::ClearFlag_Color);
            device->BindRenderTarget(nullptr);
            PixelReadback r = rt->ReadPixels();   // auto-Resolve + read resolve fbo
            CHECK_MSG(r.ok && r.pixels.size() >= 4
                      && r.pixels[0] > 200 && r.pixels[1] < 60,
                      "MSAA RT readback failed (must read resolve FBO, not multisample)");
        } else {
            CHECK_MSG(true, "MSAA RT unavailable on this GPU - skipped");
        }
    }

    // Float RT readback rejected (MF3): glReadPixels RGBA/UNSIGNED_BYTE on a float
    // FBO is not guaranteed in GLES3/WebGL2 -> ok=false rather than garbage.
    {
        if (device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
            RenderTextureOptions o; o.colorFormat = RHI::PixelFormat::RGBA16F;
            auto rt = RenderTexture::Create(8, 8, o);
            if (rt) {
                PixelReadback r = rt->ReadPixels();
                CHECK_MSG(!r.ok, "float (RGBA16F) RT readback must return ok=false in v1");
            } else {
                CHECK_MSG(true, "float RT creation failed - skipped");
            }
        } else {
            CHECK_MSG(true, "float RT unsupported on this GPU - skipped");
        }
    }

    // SavePNG end-to-end: encode (IO::EncodePng / stb writer) -> file -> decode
    // back. Verifies the new encoder emits a valid PNG with correct dims/color.
    {
        auto rt = RenderTexture::Create(8, 8);
        if (rt) {
            device->BindRenderTarget(rt->Handle());
            device->SetClearColor(Color{ 0.0f, 1.0f, 0.0f, 1.0f });   // green
            device->Clear(RHI::ClearFlag_Color);
            device->BindRenderTarget(nullptr);

            const char* path = "rt_savepng_roundtrip.png";
            const bool saved = rt->SavePNG(path);
            CHECK(saved);
            if (saved) {
                std::vector<char> bytes;
                {   // scope: ifstream must close before std::remove (Windows won't
                    // delete an open file - else the test litters cwd).
                    std::ifstream f(path, std::ios::binary);
                    bytes.assign(std::istreambuf_iterator<char>(f),
                                 std::istreambuf_iterator<char>());
                }
                auto dec = Fire2D::IO::DecodePng(bytes.data(), bytes.size());
                CHECK_MSG(dec.ok() && dec.width == 8 && dec.height == 8
                          && dec.rgba.size() >= 4
                          && dec.rgba[0] < 60 && dec.rgba[1] > 200,
                          "SavePNG produced an invalid or garbled PNG");
                std::remove(path);
            }
        }
    }

    device->BindRenderTarget(nullptr);
}

// Graphics::Blit (Tier 2): material-less copy, material overload, and the
// src==dst read-while-write guard. Uniform-color fills keep it orientation-
// agnostic (a copy of a solid color is the same color whichever way up).
void RunRenderTextureBlitTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderTextureBlit");

    auto src = RenderTexture::Create(8, 8);
    auto dst = RenderTexture::Create(8, 8);
    CHECK(src != nullptr && dst != nullptr);
    if (!src || !dst) return;

    auto clearRT = [&](RenderTexture& rt, const Color& c) {
        device->BindRenderTarget(rt.Handle());
        device->SetClearColor(c);
        device->Clear(RHI::ClearFlag_Color);
        device->BindRenderTarget(nullptr);
    };
    auto center = [&](RenderTexture& rt, int ch) -> int {
        PixelReadback r = rt.ReadPixels();
        const size_t c = (4 * 8 + 4) * 4;
        return (r.ok && r.pixels.size() > c + 3) ? (int)r.pixels[c + ch] : -1;
    };

    // Material-less copy: src(blue) -> dst(was red). dst must become blue.
    clearRT(*src, Color{ 0.0f, 0.0f, 1.0f, 1.0f });
    clearRT(*dst, Color{ 1.0f, 0.0f, 0.0f, 1.0f });
    Blit(*src, *dst);
    CHECK_MSG(center(*dst, 2) > 200 && center(*dst, 0) < 60,
              "Blit copy did not overwrite dst with src color");

    // Material overload (caller-supplied passthrough copy material).
    clearRT(*dst, Color{ 1.0f, 0.0f, 0.0f, 1.0f });
    auto copyMat = std::make_shared<Material>(BuiltinShaders::Blit());
    Blit(src->AsTexture(), *dst, *copyMat);
    CHECK_MSG(center(*dst, 2) > 200 && center(*dst, 0) < 60,
              "Blit(src,dst,material) did not copy");

    // src == dst guard: must be a no-op (read-while-write skipped) -> stays green.
    clearRT(*dst, Color{ 0.0f, 1.0f, 0.0f, 1.0f });
    Blit(*dst, *dst);
    CHECK_MSG(center(*dst, 1) > 200 && center(*dst, 0) < 60 && center(*dst, 2) < 60,
              "Blit(rt,rt) must be a no-op (src==dst guard)");

    device->BindRenderTarget(nullptr);
}

// RenderTexture::CreateForCamera must produce a depth-capable RT (Tier 3 footgun:
// a camera target without depth makes opaque z-test silently no-op). Render a NEAR
// green quad, then a FAR red quad, both via the opaque depth-tested Mesh shader.
// With depth: far fails z-test -> center stays GREEN. Without a depth buffer: the
// far quad (drawn last) overwrites -> center RED. So green proves depth works.
void RunRenderTextureCameraTargetTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderTextureCameraTarget");

    auto rt = RenderTexture::CreateForCamera(32, 32);
    CHECK(rt != nullptr);
    if (!rt) return;

    BaseCamera cam(2.0f);   // ortho, eye at z=+10 looking -Z: world z=0 nearer than z=-1
    cam.SetViewport(32, 32);
    cam.MakeMain();

    auto matM   = std::make_shared<Material>(BuiltinShaders::Unlit());
    matM->SetColor("_Tint", Color::White());
    auto greenQ = Primitives::LitQuad({ 1.0f, 1.0f }, Color{ 0,1,0,1 });
    auto redQ   = Primitives::LitQuad({ 1.0f, 1.0f }, Color{ 1,0,0,1 });

    device->BindRenderTarget(rt->Handle());
    device->SetClearColor(Color{ 0.0f, 0.0f, 0.0f, 1.0f });
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    SetModelMatrix(Math::Mat4::Translation(Math::Vec3{ 0.0f, 0.0f, 0.0f }));   // near
    greenQ->Draw(*matM);
    SetModelMatrix(Math::Mat4::Translation(Math::Vec3{ 0.0f, 0.0f, -1.0f }));  // far (behind)
    redQ->Draw(*matM);
    SetModelMatrix(Math::Mat4::Identity());
    device->BindRenderTarget(nullptr);

    PixelReadback r = rt->ReadPixels();
    const size_t c = (16 * 32 + 16) * 4;
    CHECK_MSG(r.ok && r.pixels.size() > c + 3
              && r.pixels[c+1] > 200 && r.pixels[c+0] < 60,
              "CreateForCamera RT lacks working depth (far quad overwrote near)");

    SetMainCamera(nullptr);
    device->BindRenderTarget(nullptr);
}

// Minimal IRenderHost for driving RenderPipeline in isolation. With no linear/
// post/grab the screen path takes the legacy fast path (EnsureSceneRT never even
// called - first && operand is false), so these are mostly no-op stubs.
struct PipelineTestHost : Fire2D::Render::IRenderHost {
    bool EnsureSceneRT(uint32_t, uint32_t, RHI::PixelFormat, bool, uint32_t) override { return false; }
    Fire2D::Graphics::RenderTexture* SceneRT() const override { return nullptr; }
    RHI::PixelFormat SceneRTFmt() const override { return RHI::PixelFormat::RGBA8; }
    void PresentFrame(const Fire2D::Graphics::PostProcessResult&) override {}
    void DrawOverlay() override {}
    void ServicePendingCapture() override {}
};

// Drives the ACTUAL Render::RenderPipeline (the relocated orchestration) end-to-
// end: a target-texture camera must render the scene into its RT through the
// pipeline. Proves RenderPipeline::RenderTargetCameras (was the inline
// Application::RenderCameraTargets) works via the new render layer.
void RunRenderPipelineTargetTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderPipelineTarget");

    Scene scene;
    scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f)->MakeMain();  // screen cam

    auto rt = RenderTexture::CreateForCamera(32, 32);
    CHECK(rt != nullptr);
    if (!rt) { SetMainCamera(nullptr); return; }
    auto* tcam = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);
    tcam->targetTexture    = rt;
    tcam->backgroundColor  = Color{ 0.0f, 0.0f, 0.0f, 1.0f };

    auto* sr = scene.Instantiate<GameObject>()->AddComponent<SpriteRenderer>();
    sr->SetTexture(Texture::White());
    sr->color   = Color{ 1.0f, 0.0f, 0.0f, 1.0f };
    sr->size    = { 1.5f, 1.5f };
    scene.Update(0.016f);   // flush pending -> renderers + cameras registered

    PostProcessStack stack;
    PostFxMask       mask;
    SceneColorGrab   grab;
    PipelineTestHost host;
    Render::RenderFrameContext ctx;
    ctx.device = device; ctx.scene = &scene;
    ctx.screenW = 64; ctx.screenH = 64;
    ctx.postStack = &stack; ctx.postFxMask = &mask; ctx.sceneColorGrab = &grab;
    ctx.host = &host;

    Render::RenderPipeline pipeline;
    pipeline.Render(ctx);   // target cam -> rt, then screen cam -> backbuffer

    PixelReadback r = rt->ReadPixels();
    const size_t c = (16 * 32 + 16) * 4;   // center
    CHECK_MSG(r.ok && r.pixels.size() > c + 3
              && r.pixels[c+0] > 200 && r.pixels[c+1] < 60 && r.pixels[c+2] < 60,
              "RenderPipeline did not render the target camera's view into its RT");

    SetMainCamera(nullptr);
    device->BindRenderTarget(nullptr);
}

// BaseCamera::cullingMask filters renderers by Renderer::renderLayer in
// Scene::Render (reads MainCamera()->cullingMask). A/B: a sprite on layer
// Default(0) and one on layer UI(1); excluding UI shows only the Default one;
// default mask shows both. Byte-identical default = no filter.
void RunRenderLayerCullTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("RenderLayerCull");

    Scene scene;
    auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);
    cam->SetViewport(32, 32);
    cam->MakeMain();

    // Default(0) sprite - left half, red.
    auto* sA = scene.Instantiate<GameObject>()->AddComponent<SpriteRenderer>();
    sA->SetTexture(Texture::White()); sA->color = Color{ 1,0,0,1 }; sA->size = { 0.8f, 2.0f };
    sA->renderLayer = RenderLayerMask::kDefault;     // 0
    sA->gameObject->transform.SetPosition(Math::Vec2{ -0.5f, 0.0f });
    // UI(1) sprite - right half, green.
    auto* sB = scene.Instantiate<GameObject>()->AddComponent<SpriteRenderer>();
    sB->SetTexture(Texture::White()); sB->color = Color{ 0,1,0,1 }; sB->size = { 0.8f, 2.0f };
    sB->renderLayer = RenderLayerMask::kUI;           // 1
    sB->gameObject->transform.SetPosition(Math::Vec2{ 0.5f, 0.0f });
    scene.Update(0.016f);

    auto rt = RenderTexture::Create(32, 32);
    CHECK(rt != nullptr);
    if (!rt) { SetMainCamera(nullptr); return; }
    auto px = [&](int x, int y, int ch) -> int {
        uint8_t p[4] = { 0,0,0,0 }; device->ReadPixelsRGBA8(x, y, 1, 1, p); return p[ch];
    };
    const int leftX = 8, rightX = 24, cy = 16;   // A region / B region / center

    // Exclude UI -> only the Default (red, left) sprite; UI (green, right) culled.
    cam->cullingMask = ~RenderLayerMask::GetMask({ "UI" });
    device->BindRenderTarget(rt->Handle());
    device->SetClearColor(Color{ 0,0,0,1 }); device->Clear(RHI::ClearFlag_Color);
    scene.Render();
    CHECK_MSG(px(leftX, cy, 0) > 150, "Default-layer sprite must render when UI is culled");
    CHECK_MSG(px(rightX, cy, 1) < 80, "UI-layer sprite must be culled by cullingMask");

    // Default mask (all) -> both visible (byte-identical no-filter).
    cam->cullingMask = RenderLayerMask::Everything();
    device->SetClearColor(Color{ 0,0,0,1 }); device->Clear(RHI::ClearFlag_Color);
    scene.Render();
    CHECK_MSG(px(leftX, cy, 0) > 150 && px(rightX, cy, 1) > 150,
              "default cullingMask must render both layers");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}

// Camera.clearFlags interpretation by RenderPipeline::ApplyCameraClear, driven
// through the real pipeline on a target RT: SolidColor clears to backgroundColor,
// alpha=0 gives a transparent RT, Nothing/Depth keep prior color content.
void RunCameraClearFlagsTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("CameraClearFlags");

    PostProcessStack stack; PostFxMask mask; SceneColorGrab grab; PipelineTestHost host;
    auto runTarget = [&](CameraClearFlags flags, const Color& bg,
                         bool prefillMagenta, uint8_t out[4]) {
        Scene scene;
        scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f)->MakeMain();  // screen cam
        auto rt = RenderTexture::CreateForCamera(32, 32);
        if (!rt) { SetMainCamera(nullptr); out[0]=out[1]=out[2]=out[3]=0; return; }
        auto* tc = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);
        tc->targetTexture = rt; tc->clearFlags = flags; tc->backgroundColor = bg;
        scene.Update(0.016f);
        if (prefillMagenta) {                       // sentinel to detect "kept content"
            device->BindRenderTarget(rt->Handle());
            device->SetClearColor(Color{ 1,0,1,1 });
            device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
            device->BindRenderTarget(nullptr);
        }
        Render::RenderFrameContext ctx;
        ctx.device = device; ctx.scene = &scene; ctx.screenW = 64; ctx.screenH = 64;
        ctx.postStack = &stack; ctx.postFxMask = &mask; ctx.sceneColorGrab = &grab; ctx.host = &host;
        Render::RenderPipeline pipe;
        pipe.Render(ctx);                           // target cam (no renderers) -> ApplyCameraClear
        PixelReadback r = rt->ReadPixels();
        const size_t c = (16 * 32 + 16) * 4;
        for (int i = 0; i < 4; ++i) out[i] = (r.ok && r.pixels.size() > c + 3) ? r.pixels[c + i] : 0;
        SetMainCamera(nullptr);
        device->BindRenderTarget(nullptr);
    };
    uint8_t p[4];

    // SolidColor -> RT cleared to backgroundColor (RenderTests: linear OFF -> raw).
    runTarget(CameraClearFlags::SolidColor, Color{ 0.1f, 0.2f, 0.3f, 1.0f }, false, p);
    CHECK_MSG(p[0] >= 18 && p[0] <= 34 && p[1] >= 43 && p[1] <= 59 && p[2] >= 68 && p[2] <= 84,
              "SolidColor must clear target RT to backgroundColor");

    // SolidColor + alpha 0 -> transparent RT (the compositing path, NOT Nothing).
    runTarget(CameraClearFlags::SolidColor, Color{ 0,0,0,0 }, false, p);
    CHECK_MSG(p[3] < 8, "SolidColor + backgroundColor.a=0 must yield a transparent RT");

    // Nothing -> prior content kept (no color/depth clear on a user RT).
    runTarget(CameraClearFlags::Nothing, Color{ 0,0,0,1 }, /*prefill=*/true, p);
    CHECK_MSG(p[0] > 200 && p[1] < 60 && p[2] > 200, "Nothing must keep prior RT content");

    // Depth -> color kept (depth-only clear; distinguishes Depth from SolidColor).
    runTarget(CameraClearFlags::Depth, Color{ 0,0,0,1 }, /*prefill=*/true, p);
    CHECK_MSG(p[0] > 200 && p[1] < 60 && p[2] > 200, "Depth must keep prior color content");
}

// Clip-convention wiring with a REAL device present. EngineTests proves the
// null-device fallback (-> GL); here we prove the camera actually consults the
// device: GLES3 reports the GL convention ([-1,1]), Direct3D 12 - [0,1].
void RunClipConventionWiringTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("ClipConventionWiring");

    // GLES3/WebGL2 has no glClipControl -> always [-1,1]; D3D12 -> [0,1].
    const bool zeroToOne = device->API() == RHI::GraphicsAPI::Direct3D12;
    CHECK(device->ClipSpaceDepthZeroToOne() == zeroToOne);

    // Camera (CurrentDevice == this device) must produce the device's ortho
    // Z-row. Ortho depth is symmetric around the camera (view-Z in [-far, far]):
    // GL gives (-1/far, 0), the [0,1] convention gives (-1/(2 far), 0.5).
    BaseCamera cam(10.0f);
    cam.SetViewport(64, 64);
    Math::Mat4 P = cam.Projection();
    const float f = cam.farClipPlane;
    CHECK_NEAR(P(2, 2), zeroToOne ? -0.5f / f : -1.0f / f, 1e-6);
    CHECK_NEAR(P(3, 2), zeroToOne ? 0.5f : 0.0f, 1e-6);
}

// _CameraDepthTexture RHI-путь: sampleable depth-текстура + BlitDepth (DepthGrab).
// Пинит новые RHI-примитивы (depthAsTexture / colorless RT / DepthTexture() /
// BlitDepth) на РЕАЛЬНОМ GLES3. Значения глубины/линеаризация - в DepthDemo
// (визуал) + LinearEyeDepth-формула в EngineTests ClipConvention (math).
void RunDepthTextureTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("DepthTexture");

    // 1. Colorless depthAsTexture RT: sampleable DepthTexture, без color attachment.
    RHI::RenderTargetDesc dd{};
    dd.width = 64; dd.height = 64;
    dd.colorFormat    = RHI::PixelFormat::Unknown;   // colorless (depth-only)
    dd.hasDepth       = true;
    dd.depthAsTexture = true;
    auto depthRT = device->CreateRenderTarget(dd);
    CHECK_MSG(depthRT != nullptr, "colorless depthAsTexture RT must create");
    if (depthRT) {
        CHECK_MSG(depthRT->DepthTexture() != nullptr, "depthAsTexture -> DepthTexture() non-null");
        CHECK(depthRT->ColorTexture() == nullptr);   // colorless
    }

    // 2. DepthGrab: BlitDepth из scene-RT (DEPTH24_STENCIL8) в sampleable depth-
    //    текстуру. scene-RT с hasStencil -> depth-формат совпадает с грабом (иначе
    //    blit = GL_INVALID_OPERATION). Возвращает non-null Texture, pooled (повтор ок).
    RHI::RenderTargetDesc sd{};
    sd.width = 64; sd.height = 64;
    sd.colorFormat = RHI::PixelFormat::RGBA8;
    sd.hasDepth = true; sd.hasStencil = true;        // DEPTH24_STENCIL8
    auto sceneRT = device->CreateRenderTarget(sd);
    CHECK(sceneRT != nullptr);
    if (sceneRT) {
        device->BindRenderTarget(sceneRT.get());
        device->Clear(RHI::ClearFlag_Depth);          // depth -> far (1.0)
        DepthGrab grab;
        auto depthTex = grab.Grab(sceneRT.get(), 64, 64);
        CHECK_MSG(depthTex != nullptr, "DepthGrab must produce a sampleable depth texture");
        CHECK(grab.Grab(sceneRT.get(), 64, 64) != nullptr);   // pooled re-grab
        device->BindRenderTarget(nullptr);
    }
}

// Render queue из Queue-тега шейдера (Unity-parity). Material с дефолтным
// renderQueue (-1) берёт очередь из шейдера: Unlit/SimpleLit=Geometry(2000,opaque),
// Sprite=Transparent(3000). Критично - opaque-меш в opaque-бакете пишет depth ДО
// _CameraDepthTexture-grab'а (баг "depth-view чёрный" был из-за дефолта 3000).
void RunRenderQueueTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    (void)device;
    Test::Suite suite("RenderQueue");

    auto meshSh = BuiltinShaders::Unlit();
    auto sprSh  = BuiltinShaders::Sprite();
    CHECK(meshSh != nullptr);
    CHECK(sprSh  != nullptr);
    if (!meshSh || !sprSh) return;

    // Shader парсит Queue-тег активного SubShader'а.
    CHECK_MSG(meshSh->RenderQueue() == 2000, "Unlit shader Queue=Geometry -> 2000");
    CHECK_MSG(sprSh->RenderQueue()  == 3000, "Sprite shader Queue=Transparent -> 3000");

    // Material с дефолтным (-1) renderQueue берёт значение ИЗ ШЕЙДЕРА (THE FIX).
    Material meshMat(meshSh);
    Material sprMat(sprSh);
    CHECK_MSG(meshMat.RenderQueue() == 2000, "Material(Unlit) default(-1) -> opaque 2000 (THE FIX)");
    CHECK_MSG(sprMat.RenderQueue()  == 3000, "Material(Sprite) default(-1) -> transparent 3000");

    // Явный override на инстанс + возврат к шейдеру через -1.
    meshMat.SetRenderQueue(1234);
    CHECK_MSG(meshMat.RenderQueue() == 1234, "SetRenderQueue override");
    meshMat.SetRenderQueue(-1);
    CHECK_MSG(meshMat.RenderQueue() == 2000, "SetRenderQueue(-1) reverts to shader queue");
}

// Sharp bilinear present (FinalPost _SHARP_UPSCALE + _SharpTexel; PresentScaling::Fit/Stretch):
// нецелый масштаб пиксель-арта. Источник 4x1 (чёрный/белый через тексель, Linear)
// растягивается на 17 пикселей (4.25x). Пиксель, целиком лежащий в одном текселе,
// обязан быть ТОЧНО его цветом (чёткий, все пиксели одного размера); смешанным
// может быть только пиксель на стыке текселей - их 3. Контроль: обычный bilinear
// (без _SHARP_UPSCALE) на том же растяжении размывает больше - тест различает.
// Целый масштаб (4x на 16 пикселей) с sharp вырождается в nearest.
void RunSharpPresentTest(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("SharpPresent");

    const uint8_t px[4 * 4] = {
        0, 0, 0, 255,   255, 255, 255, 255,   0, 0, 0, 255,   255, 255, 255, 255,
    };
    auto src = Texture::FromPixels(px, 4, 1, RHI::PixelFormat::RGBA8);  // Linear, ClampToEdge
    auto mat = std::make_shared<Material>(BuiltinShaders::FinalPost());
    CHECK(src != nullptr);
    if (!src) return;

    // Растянуть src на w пикселей; красный канал каждого пикселя.
    auto stretch = [&](uint32_t w, float pixelsPerTexel) {
        std::vector<int> out;
        auto dst = RenderTexture::Create(w, 1);
        if (!dst) return out;
        if (pixelsPerTexel > 0.0f) mat->EnableKeyword("_SHARP_UPSCALE");
        else                       mat->DisableKeyword("_SHARP_UPSCALE");
        mat->SetVec4("_SharpTexel", Math::Vec4{ 4.0f, 1.0f, pixelsPerTexel, 1.0f });
        Blit(src, *dst, *mat);
        device->BindRenderTarget(nullptr);
        PixelReadback r = dst->ReadPixels();
        if (r.ok && r.pixels.size() >= (size_t)w * 4)
            for (uint32_t x = 0; x < w; ++x) out.push_back(r.pixels[(size_t)x * 4]);
        return out;
    };
    auto texelColor = [](int t) { return (t & 1) ? 255 : 0; };
    auto blendedCount = [](const std::vector<int>& v) {
        int n = 0;
        for (int c : v) if (c > 1 && c < 254) ++n;
        return n;
    };

    // ---------- 4.25x: чёткие пиксели, переход только на стыках ----------
    const uint32_t W = 17;
    const float    k = (float)W / 4.0f;
    const auto sharp = stretch(W, k);
    CHECK(sharp.size() == W);
    int crispWrong = 0;
    for (uint32_t x = 0; x < sharp.size(); ++x) {
        const int t0 = (int)std::floor((float)x / k);
        const int t1 = (int)std::floor((float)(x + 1) / k - 1e-4f);
        if (t0 == t1 && std::abs(sharp[x] - texelColor(t0)) > 1) ++crispWrong;
    }
    CHECK_MSG(crispWrong == 0, "sharp: a pixel inside one texel must be exactly that texel's color");
    CHECK_MSG(blendedCount(sharp) <= 3, "sharp: only the 3 pixels on texel seams may blend");

    // ---------- контроль: обычный bilinear размывает больше ----------
    const auto plain = stretch(W, 0.0f);
    CHECK(plain.size() == W);
    CHECK_MSG(blendedCount(plain) > 3, "control: plain bilinear must blur more (the test discriminates)");

    // ---------- целый масштаб: = nearest ----------
    const auto whole = stretch(16, 4.0f);
    CHECK(whole.size() == 16);
    int wholeWrong = 0;
    for (uint32_t x = 0; x < whole.size(); ++x)
        if (std::abs(whole[x] - texelColor((int)x / 4)) > 1) ++wholeWrong;
    CHECK_MSG(wholeWrong == 0, "sharp at a whole scale must equal nearest");
}

void RunApplicationTests();

int main(int, char**) {
    // Без буфера: при падении видно, на каком тесте (вывод в файл/пайп иначе теряется).
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Test::InstallCrashReport();
    SetLogLevel(std::getenv("FIRE2D_TEST_LOG") ? LogLevel::Info : LogLevel::Off);

    WindowDesc desc;
    desc.title     = "Fire2D RenderTests";
    desc.width     = 64;
    desc.height    = 64;
    desc.vsync     = false;
    desc.resizable = false;
    // FIRE2D_RHI=d3d12 - те же тесты на Direct3D 12 (окно без GL-контекста).
    const char* rhiEnv = std::getenv("FIRE2D_RHI");
    const bool  d3d12  = rhiEnv && std::string(rhiEnv) == "d3d12";
    auto window = std::make_unique<Window>(desc, d3d12 ? WindowSurface::None : WindowSurface::OpenGLES);
    if (!window->IsValid()) {
        std::printf("[SKIP] no window/GL context (headless?) - render tests skipped\n");
        return 0;  // vacuous pass - CI без дисплея не должен давать ложный fail
    }

    {
        Test::Suite s("GraphicsOutput");
        CHECK(window->IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::WindowEvents));
        CHECK(window->IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::WindowManagement));
        CHECK(window->IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::VSync));
        CHECK(window->HasGLContext() == !d3d12);
#ifdef _WIN32
        CHECK(window->IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::NativeWindow));
#endif
    }

    auto device = RHI::CreateDevice(d3d12 ? RHI::GraphicsAPI::Direct3D12 : RHI::GraphicsAPI::OpenGLES3);
    RHI::DeviceInitInfo info;
    info.glProcLoader = window->GLProcLoader();
    info.nativeWindow = window->NativeWindowHandle();
    info.width        = window->Width();
    info.height       = window->Height();
    info.debugLayer   = std::getenv("FIRE2D_D3D12_DEBUG") != nullptr;
    if (!device || !device->Initialize(info)) {
        std::printf("[SKIP] device init failed - render tests skipped\n");
        return 0;
    }
    std::printf("render backend: %s\n", d3d12 ? "Direct3D 12" : "OpenGL ES 3");
    Graphics::SetCurrentDevice(device.get());

    RunDepthClearTest(device.get());
    RunSceneColorBlitTest(device.get());
    RunBlendOpTest(device.get());
    RunSpriteWorldGeometryTest(device.get());
    RunMeshModelMatrixTest(device.get());
    RunClipConventionWiringTest(device.get());
    RunRenderTextureOrientationTest(device.get());
    RunRenderTextureReadbackTest(device.get());
    RunRenderTextureBlitTest(device.get());
    RunRenderTextureCameraTargetTest(device.get());
    RunRenderPipelineTargetTest(device.get());
    RunRenderLayerCullTest(device.get());
    RunCameraClearFlagsTest(device.get());
    RunDepthTextureTest(device.get());
    RunRenderQueueTest(device.get());
    RunSharpPresentTest(device.get());
    RunLightingTests(device.get());
    RunShadowTests(device.get());
    RunAmbientOcclusionTests(device.get());
    RunShaderPassTests(device.get());
    RunUnlitTests(device.get());
    RunPbrTests(device.get());
    RunHdrTests(device.get());
    RunReflectionTests(device.get());
    RunVolumetricFogTests(device.get());
    RunLensFlareTests(device.get());
    RunTextureCompressionTests(device.get());
    RunSkinnedMeshTests(device.get());
    RunTextTests(device.get());
    RunDebugDrawTests(device.get());
    RunCullingTests(device.get());
    RunDeviceFeatureTests(device.get());
    RunAsyncManifestTests(device.get());
    RunRayTracingTests(device.get());

    // Teardown: GPU-ресурсы (rt/mesh/material) уже умерли в RunDepthClearTest
    // пока контекст жив; теперь снимаем device-current, гасим device, потом окно.
    Graphics::SetCurrentDevice(nullptr);
    device->Shutdown();
    device.reset();
    window.reset();

    RunApplicationTests();

    std::printf("\n%s: %d/%d checks passed, %d failed\n",
                Test::g_Failures ? "RESULT" : "ALL PASS",
                Test::g_Checks - Test::g_Failures, Test::g_Checks, Test::g_Failures);
    return Test::g_Failures;
}
