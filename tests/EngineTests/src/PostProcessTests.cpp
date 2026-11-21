// Post-processing: BaseCamera::InverseViewProjection round-trip + EngineConstants
// layout (u_InvViewProj append) + PostProcessStack pure scheduling + management
// API. Всё headless (без GL): математика + чистые функции + список эффектов.
// Пиксельная корректность (banding, V-flip) проверяется визуально в WaterDemo.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/EngineConstants.h>
#include <Fire2D/Graphics/PostProcess/PostProcessStack.h>
#include <Fire2D/Graphics/PostProcess/PostEffect.h>
#include <Fire2D/Graphics/Volume/VolumeStack.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Vec4.h>

#include <cstddef>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Тестовый эффект без GL - только участвует в списке/порядке/активности стека.
struct DummyEffect : Graphics::PostEffect {
    void Render(Graphics::PostProcessContext&) override {}
};

// world → clip (VP) → world (InvVP) должно вернуть исходную точку.
void CheckRoundTrip(const Graphics::BaseCamera& cam, Vec2 world) {
    const Mat4 vp  = cam.ViewProjection();
    const Mat4 ivp = cam.InverseViewProjection();
    const Vec4 clip = vp  * Vec4{ world.x, world.y, 0.0f, 1.0f };
    const Vec4 back = ivp * clip;
    CHECK_NEAR(back.x, world.x, 1e-3);
    CHECK_NEAR(back.y, world.y, 1e-3);
}

} // namespace

void RunPostProcessTests() {
    Test::Suite s("PostProcess");

    // ---------- EngineConstants layout (u_InvViewProj + 3D-camera append) ----------
    // static_assert в заголовке уже гейтит компиляцию; дублируем рантайм-CHECK
    // как явную регрессию на размер/offset.
    // v10 (Phase 1 3D-pipeline): + u_CameraForward/Up/NearFarFovAspect = 400 байт.
    // v12: + u_Model (per-draw MODEL, MeshRenderer) @ offset 400 = 464 байт.
    CHECK(sizeof(Graphics::EngineConstantsLayout) == 464);
    CHECK(offsetof(Graphics::EngineConstantsLayout, u_InvViewProj)      == 288);
    CHECK(offsetof(Graphics::EngineConstantsLayout, u_CameraForward)    == 352);
    CHECK(offsetof(Graphics::EngineConstantsLayout, u_CameraUp)         == 368);
    CHECK(offsetof(Graphics::EngineConstantsLayout, u_NearFarFovAspect) == 384);
    CHECK(offsetof(Graphics::EngineConstantsLayout, u_Model)            == 400);

    // ---------- BaseCamera::InverseViewProjection round-trip ----------
    // Сетка конфигов: position / rotation / zoom / aspect.
    {
        Graphics::BaseCamera cam(10.0f);
        cam.SetViewport(1280, 720);
        CheckRoundTrip(cam, { 0, 0 });
        CheckRoundTrip(cam, { 3.5f, -2.0f });
        CheckRoundTrip(cam, { -7.0f, 4.25f });
    }
    {
        Graphics::BaseCamera cam(6.0f);
        cam.SetViewport(800, 600);
        cam.SetPosition(Vec2{ 5.0f, -3.0f }).SetRotation2D(0.4f);
        cam.zoom     = 1.5f;
        CheckRoundTrip(cam, { 5.0f, -3.0f });   // == camera center
        CheckRoundTrip(cam, { 9.0f, 1.0f });
        CheckRoundTrip(cam, { -1.0f, -8.0f });
    }
    {
        Graphics::BaseCamera cam(20.0f);
        cam.SetViewport(1920, 1080);
        cam.SetPosition(Vec2{ -12.0f, 7.0f }).SetRotation2D(-1.1f);
        cam.zoom     = 0.75f;
        CheckRoundTrip(cam, { -12.0f, 7.0f });
        CheckRoundTrip(cam, { 0.0f, 0.0f });
        CheckRoundTrip(cam, { 30.0f, -20.0f });
    }

    // VP * InvVP == Identity (полная матричная инверсия).
    {
        Graphics::BaseCamera cam(12.0f);
        cam.SetViewport(1600, 900);
        cam.SetPosition(Vec2{ 2.0f, 8.0f }).SetRotation2D(0.7f);
        cam.zoom     = 1.25f;
        const Mat4 prod = cam.ViewProjection() * cam.InverseViewProjection();
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                CHECK_NEAR(prod(c, r), (c == r) ? 1.0 : 0.0, 1e-4);
    }

    // Согласованность с ScreenToWorld: InvVP(NDC от экранной точки) == ScreenToWorld.
    {
        Graphics::BaseCamera cam(8.0f);
        cam.SetViewport(1280, 720);
        cam.SetPosition(Vec2{ 4.0f, -1.0f }).SetRotation2D(0.3f);
        cam.zoom     = 1.1f;
        const Mat4 ivp = cam.InverseViewProjection();
        const float scr[][2] = { { 0, 0 }, { 1280, 720 }, { 640, 360 }, { 200, 500 } };
        for (auto& p : scr) {
            const Vec2 viaS2W = cam.ScreenToWorld({ p[0], p[1] });
            const float ndcX =        (p[0] / 1280.0f) * 2.0f - 1.0f;
            const float ndcY = 1.0f - (p[1] /  720.0f) * 2.0f;
            const Vec4 w = ivp * Vec4{ ndcX, ndcY, 0.0f, 1.0f };
            CHECK_NEAR(w.x, viaS2W.x, 1e-3);
            CHECK_NEAR(w.y, viaS2W.y, 1e-3);
        }
    }

    // ---------- PostProcessStack pure scheduling (ping-pong) ----------
    using PP = Graphics::PostProcessStack;
    CHECK(PP::FinalBufferIndex(0) == -1);          // нет активных
    for (int n = 1; n <= 5; ++n) {
        CHECK(PP::FinalBufferIndex(n) == PP::DestBufferIndex(n - 1));
        for (int k = 0; k < n; ++k) {
            const int dst = PP::DestBufferIndex(k);
            CHECK(dst == 0 || dst == 1);
            if (k > 0) {
                // src ступени k = dst ступени k-1; не должен совпадать с её dst.
                CHECK(PP::DestBufferIndex(k - 1) != dst);
            }
        }
    }

    // ---------- PostProcessStack management API (no GL) ----------
    {
        Graphics::PostProcessStack stack;
        const Graphics::VolumeStack volumes;
        CHECK(stack.Size() == 0);
        CHECK(!stack.HasActiveEffects(volumes));
        CHECK(stack.ActiveCount(volumes) == 0);

        auto a = std::make_shared<DummyEffect>(); a->SetName("a");
        auto b = std::make_shared<DummyEffect>(); b->SetName("b");
        auto c = std::make_shared<DummyEffect>(); c->SetName("c");
        Graphics::PostEffect* pa = stack.Add(a);
        Graphics::PostEffect* pb = stack.Add(b);
        Graphics::PostEffect* pc = stack.Add(c);

        CHECK(stack.Size() == 3);
        CHECK(stack.HasActiveEffects(volumes));
        CHECK(stack.ActiveCount(volumes) == 3);
        CHECK(stack.EffectAt(0) == pa && stack.EffectAt(1) == pb && stack.EffectAt(2) == pc);
        CHECK(stack.Find("b") == pb);
        CHECK(stack.Find("nope") == nullptr);

        // SetEnabled(false) на среднем эффекте уменьшает ActiveCount, Size не трогает.
        pb->SetEnabled(false);
        CHECK(stack.ActiveCount(volumes) == 2);
        CHECK(stack.Size() == 3);
        CHECK(stack.HasActiveEffects(volumes));
        pb->SetEnabled(true);
        CHECK(stack.ActiveCount(volumes) == 3);

        // Reorder by pointer identity.
        stack.ToFront(pc);                          // c a b
        CHECK(stack.EffectAt(0) == pc && stack.EffectAt(1) == pa && stack.EffectAt(2) == pb);
        stack.ToBack(pc);                           // a b c
        CHECK(stack.EffectAt(0) == pa && stack.EffectAt(1) == pb && stack.EffectAt(2) == pc);
        stack.MoveBefore(pc, pa);                    // c a b
        CHECK(stack.EffectAt(0) == pc && stack.EffectAt(1) == pa && stack.EffectAt(2) == pb);
        stack.MoveAfter(pc, pb);                     // a b c
        CHECK(stack.EffectAt(0) == pa && stack.EffectAt(1) == pb && stack.EffectAt(2) == pc);

        // Remove + Clear.
        stack.Remove(pb);                           // a c
        CHECK(stack.Size() == 2);
        CHECK(stack.EffectAt(0) == pa && stack.EffectAt(1) == pc);
        CHECK(stack.Find("b") == nullptr);
        stack.Clear();
        CHECK(stack.Size() == 0);
        CHECK(!stack.HasActiveEffects(volumes));
    }
}
