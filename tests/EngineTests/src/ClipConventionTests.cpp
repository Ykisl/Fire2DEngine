// Backend-driven clip-space depth convention: Mat4::Ortho/Perspective zeroToOne
// (GL [-1,1] vs D3D/Vulkan/Metal [0,1]), GL byte-identical regression, and
// BaseCamera null-device safety (no GPU backend -> GL convention). Pins that the
// GL path is untouched and the [0,1] path maps near/far correctly.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>

using namespace Fire2D;
using namespace Fire2D::Math;
using Fire2D::Graphics::BaseCamera;

namespace {
// NDC depth of an on-axis view-space point through projection P (perspective
// divide applied). On-axis so x/y don't matter for the depth read.
float NdcZ(const Mat4& P, float viewZ) {
    Vec4 clip = P * Vec4{ 0.0f, 0.0f, viewZ, 1.0f };
    return clip.w != 0.0f ? clip.z / clip.w : clip.z;
}
}

void RunClipConventionTests() {
    Test::Suite s("ClipConvention");

    const float n = 1.0f, fz = 10.0f;

    // ---------- Ortho: near/far plane -> NDC depth ----------
    // View-z = -near is the near plane, -far the far plane (camera looks -Z).
    Mat4 orthoNO = Mat4::Ortho(-1, 1, -1, 1, n, fz, /*zeroToOne=*/false);
    Mat4 orthoZO = Mat4::Ortho(-1, 1, -1, 1, n, fz, /*zeroToOne=*/true);
    CHECK_NEAR(NdcZ(orthoNO, -n),  -1.0, 1e-5);   // GL near = -1
    CHECK_NEAR(NdcZ(orthoNO, -fz),  1.0, 1e-5);   // GL far  = +1
    CHECK_NEAR(NdcZ(orthoZO, -n),   0.0, 1e-5);   // [0,1] near = 0
    CHECK_NEAR(NdcZ(orthoZO, -fz),  1.0, 1e-5);   // [0,1] far  = +1 (same as GL)
    // X/Y mapping is convention-independent (only the Z-row changes).
    {
        Vec4 a = orthoNO * Vec4{ 0.5f, -0.25f, -3.0f, 1.0f };
        Vec4 b = orthoZO * Vec4{ 0.5f, -0.25f, -3.0f, 1.0f };
        CHECK_NEAR(a.x, b.x, 1e-6); CHECK_NEAR(a.y, b.y, 1e-6);
    }

    // ---------- Perspective: near/far plane -> NDC depth ----------
    const float fov = 90.0f * 3.14159265f / 180.0f;
    Mat4 perspNO = Mat4::Perspective(fov, 1.0f, n, fz, false);
    Mat4 perspZO = Mat4::Perspective(fov, 1.0f, n, fz, true);
    CHECK_NEAR(NdcZ(perspNO, -n),  -1.0, 1e-4);   // GL near = -1
    CHECK_NEAR(NdcZ(perspNO, -fz),  1.0, 1e-4);   // GL far  = +1
    CHECK_NEAR(NdcZ(perspZO, -n),   0.0, 1e-4);   // [0,1] near = 0
    CHECK_NEAR(NdcZ(perspZO, -fz),  1.0, 1e-4);   // [0,1] far  = +1
    // X/Y and w identical (depth convention touches only Z-row).
    {
        Vec4 a = perspNO * Vec4{ 0.5f, -0.25f, -4.0f, 1.0f };
        Vec4 b = perspZO * Vec4{ 0.5f, -0.25f, -4.0f, 1.0f };
        CHECK_NEAR(a.x, b.x, 1e-6); CHECK_NEAR(a.y, b.y, 1e-6); CHECK_NEAR(a.w, b.w, 1e-6);
    }

    // ---------- GL byte-identical regression ----------
    // Default-arg overload must equal explicit zeroToOne=false bit for bit -
    // pins that adding the param did not perturb the GL path at all.
    {
        Mat4 d = Mat4::Ortho(-2, 3, -1, 4, 0.5f, 50.0f);          // default arg
        Mat4 e = Mat4::Ortho(-2, 3, -1, 4, 0.5f, 50.0f, false);   // explicit
        bool same = true;
        for (int i = 0; i < 16; ++i) if (d.m[i] != e.m[i]) same = false;
        CHECK(same);

        Mat4 pd = Mat4::Perspective(1.2f, 1.5f, 0.3f, 200.0f);
        Mat4 pe = Mat4::Perspective(1.2f, 1.5f, 0.3f, 200.0f, false);
        bool psame = true;
        for (int i = 0; i < 16; ++i) if (pd.m[i] != pe.m[i]) psame = false;
        CHECK(psame);

        // Pin the exact legacy GL Z-row values (the historical hardcode).
        CHECK_NEAR(e(2, 2), -2.0f / (50.0f - 0.5f), 1e-6);
        CHECK_NEAR(e(3, 2), -(50.0f + 0.5f) / (50.0f - 0.5f), 1e-6);
    }

    // ---------- BaseCamera null-device safety -> GL convention ----------
    // EngineTests is headless (no CurrentDevice). The camera must fall back to
    // GL [-1,1] - its ortho Projection's Z-row matches the NO (GL) formula. Ortho
    // depth is symmetric around the camera: view-Z in [-far, far] (zNear = -far),
    // so the Z row is (-1/far, 0) - nearClipPlane takes no part.
    {
        BaseCamera cam(10.0f);
        cam.SetViewport(800, 600);
        Mat4 P = cam.Projection();   // ortho, default far=1000
        CHECK_NEAR(P(2, 2), -1.0f / cam.farClipPlane, 1e-6);
        CHECK_NEAR(P(3, 2), 0.0f, 1e-6);
        cam.nearClipPlane = 5.0f;    // ignored by ortho
        CHECK_NEAR(cam.Projection()(2, 2), -1.0f / cam.farClipPlane, 1e-6);
    }

    // ---------- projectionOverride (Unity Camera.projectionMatrix) ----------
    // When set, Projection() returns the override verbatim (planar-mirror oblique
    // matrices etc.); reset() falls back to the ortho/perspective build.
    {
        BaseCamera cam(10.0f);
        cam.SetViewport(800, 600);
        const Mat4 custom = Mat4::Perspective(1.0f, 1.5f, 0.5f, 50.0f);
        cam.projectionOverride = custom;
        const Mat4 P = cam.Projection();
        bool same = true;
        for (int i = 0; i < 16; ++i) if (P.m[i] != custom.m[i]) same = false;
        CHECK_MSG(same, "projectionOverride must make Projection() return it verbatim");
        cam.projectionOverride.reset();
        CHECK_NEAR(cam.Projection()(2, 2), -1.0f / cam.farClipPlane, 1e-6);  // back to ortho build
    }

    // ---------- Screen<->World Vec3 round-trip (Unity ScreenToWorldPoint /
    //            WorldToScreenPoint): x,y = пиксели, z = дистанция от камеры ----
    {
        // Ortho: камера на (2,-1), отодвинута на z=10 (дефолт standalone) вдоль -Z.
        BaseCamera cam(10.0f);
        cam.SetViewport(800, 600);
        cam.SetPosition(Vec2{ 2.0f, -1.0f });
        const Vec3 P{ 3.0f, 1.5f, 0.0f };
        const Vec3 scr = cam.WorldToScreen(P);
        CHECK_NEAR(scr.z, cam.Position().z, 1e-4);   // дистанция = 10 (точка в z=0 плоскости)
        const Vec3 back = cam.ScreenToWorld(scr);    // round-trip
        CHECK_NEAR(back.x, P.x, 1e-3);
        CHECK_NEAR(back.y, P.y, 1e-3);
        CHECK_NEAR(back.z, P.z, 1e-3);
        // Vec2-перегрузка согласована с Vec3 по xy (плоскость z=0).
        const Vec2 scr2 = cam.WorldToScreen(Vec2{ P.x, P.y });
        CHECK_NEAR(scr2.x, scr.x, 1e-4);
        CHECK_NEAR(scr2.y, scr.y, 1e-4);
    }
    {
        // Perspective: камера на (0,0,10) смотрит -Z. Точка в 8 ед. ПЕРЕД ней.
        BaseCamera cam;
        cam.projectionType = BaseCamera::ProjectionType::Perspective;
        cam.fov           = 60.0f * 3.14159265f / 180.0f;
        cam.nearClipPlane = 0.1f;
        cam.farClipPlane  = 1000.0f;
        cam.SetPosition(Vec3{ 0.0f, 0.0f, 10.0f });   // поворот Identity: вдоль -Z
        cam.SetViewport(800, 600);
        const Vec3 P{ 1.0f, 0.5f, 2.0f };            // world z=2 → 8 ед. перед камерой
        const Vec3 scr = cam.WorldToScreen(P);
        CHECK_NEAR(scr.z, 8.0f, 1e-3);               // глубина = дистанция вдоль forward
        // Точка на оптической оси проецируется в центр экрана.
        const Vec3 axis = cam.WorldToScreen(Vec3{ 0.0f, 0.0f, 0.0f });
        CHECK_NEAR(axis.x, 400.0f, 1e-2);
        CHECK_NEAR(axis.y, 300.0f, 1e-2);
        const Vec3 back = cam.ScreenToWorld(scr);    // round-trip через InverseViewProjection
        CHECK_NEAR(back.x, P.x, 1e-2);
        CHECK_NEAR(back.y, P.y, 1e-2);
        CHECK_NEAR(back.z, P.z, 1e-2);
    }

    // ---------- LinearEyeDepth (зеркало инжектируемого shader-хелпера) ----------
    // Пинит формулу + ДОКАЗЫВАЕТ backend-независимость: одна (convention-
    // independent) формула восстанавливает eye-дистанцию из window-depth,
    // посчитанной через ОБЕ clip-конвенции - GL [-1,1] (zeroToOne=false) И
    // D3D/Vulkan/Metal [0,1] (zeroToOne=true). window-depth для данной дистанции
    // ТОЖДЕСТВЕНЕН в обеих → RHI-leak'а нет (см. HlslInjector LinearEyeDepth).
    {
        const float n = 0.5f, fz = 80.0f;
        const float fov = 60.0f * 3.14159265f / 180.0f, aspect = 1.5f;
        const Mat4 Pgl = Mat4::Perspective(fov, aspect, n, fz, /*zeroToOne=*/false); // GL NDC [-1,1]
        const Mat4 Pzo = Mat4::Perspective(fov, aspect, n, fz, /*zeroToOne=*/true);  // D3D/etc [0,1]
        // Convention-INDEPENDENT формула из HlslInjector (чистая функция near/far).
        auto linearEyeDepth = [&](float d) { return (n * fz) / (fz - d * (fz - n)); };
        // window-depth из NDC: GL = 0.5*ndc+0.5 ([-1,1]→[0,1]); ZO = ndc (уже [0,1]).
        auto winDepth = [](const Mat4& P, float dist, bool zo) {
            const Vec4 clip = P * Vec4{ 0.0f, 0.0f, -dist, 1.0f };  // eye z = -dist (перед камерой)
            const float ndc = clip.z / clip.w;
            return zo ? ndc : (ndc * 0.5f + 0.5f);
        };
        for (float dist : { 1.0f, 5.0f, 20.0f, 60.0f }) {
            const float dGl = winDepth(Pgl, dist, false);
            const float dZo = winDepth(Pzo, dist, true);
            CHECK_NEAR(dGl, dZo, 1e-5);                           // window-depth ОДИНАКОВ в обеих конвенциях
            CHECK_NEAR(linearEyeDepth(dGl), dist, dist * 2e-3f);  // одна формула -> дистанция (GL)
            CHECK_NEAR(linearEyeDepth(dZo), dist, dist * 2e-3f);  // ... и [0,1]/D3D
        }
        // Граничные: near plane -> ~n, far plane -> ~far.
        CHECK_NEAR(linearEyeDepth(0.0f), n,  1e-3);
        CHECK_NEAR(linearEyeDepth(1.0f), fz, 1e-2);
    }
}
