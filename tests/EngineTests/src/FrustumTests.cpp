// Math::Plane / Math::Frustum + BaseCamera::ViewFrustum. Плоскости из
// ViewProjection в обеих NDC-конвенциях глубины (GL [-1,1], D3D/Vulkan/Metal
// [0,1]): ошибка в ближней плоскости при неверной конвенции ловится точкой
// между камерой и near. Intersects(Bounds) консервативный: видимое не
// отсекается никогда, NaN - "видим".
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Math/Bounds.h>
#include <Fire2D/Math/Frustum.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Plane.h>

#include <cmath>
#include <limits>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

Bounds Box(Vec3 c, Vec3 size) { return Bounds(c, size); }

// Перспективная камера в (0, 0, 10), смотрит вдоль -Z: fov 60, aspect 1, near 1, far 100.
Mat4 PerspectiveVP(bool zeroToOne) {
    Graphics::BaseCamera cam;
    cam.SetViewport(100, 100);
    cam.SetPerspective(60.0f, 1.0f, 100.0f).SetPosition(Vec3{ 0, 0, 10 });
    return Mat4::Perspective(cam.fov, 1.0f, 1.0f, 100.0f, zeroToOne) * cam.View();
}

} // namespace

void RunFrustumTests() {
    Test::Suite s("Frustum");

    // ---------- Plane ----------
    {
        const Plane p = Plane::FromPointNormal({ 0, 2, 0 }, { 0, 3, 0 }).Normalized();
        CHECK_NEAR(p.SignedDistance({ 5, 7, -1 }), 5.0f, 1e-5f);    // единичная нормаль - метры
        CHECK_NEAR(p.SignedDistance({ 0, -1, 0 }), -3.0f, 1e-5f);
        const Plane zero{ { 0, 0, 0 }, 2.0f };
        CHECK(zero.Normalized().distance == 2.0f);                   // вырожденная - без деления на 0
    }

    // ---------- ortho: стороны, плоскости нормированы, глубина симметрична ----------
    {
        Graphics::BaseCamera cam(10.0f);                             // видно 10 по высоте
        cam.SetViewport(200, 100);                                   // aspect 2: x в [-10, 10], y в [-5, 5]
        cam.SetPosition(Vec3{ 0, 0, 10 });
        cam.farClipPlane = 50.0f;                                    // ortho: z в [10 - 50, 10 + 50]
        const Frustum f = cam.ViewFrustum();

        CHECK(f.Contains({ 0, 0, 0 }));
        CHECK(f.Contains({ 9.9f, 4.9f, 0 }));
        CHECK(!f.Contains({ 10.1f, 0, 0 }));
        CHECK(!f.Contains({ -10.1f, 0, 0 }));
        CHECK(!f.Contains({ 0, 5.1f, 0 }));
        CHECK(!f.Contains({ 0, -5.1f, 0 }));
        CHECK(f.Contains({ 0, 0, -39.0f }) && !f.Contains({ 0, 0, -41.0f }));
        CHECK_MSG(f.Contains({ 0, 0, 59.0f }) && !f.Contains({ 0, 0, 61.0f }),
                  "ortho sees symmetrically around the camera (2D: no z offset needed)");
        CHECK_NEAR(f.planes[Frustum::kLeft].SignedDistance({ -7, 0, 0 }), 3.0f, 1e-4f);
        CHECK_NEAR(f.planes[Frustum::kTop].SignedDistance({ 0, 1, 0 }), 4.0f, 1e-4f);
    }

    // ---------- perspective: near/far в обеих конвенциях ----------
    for (const bool zo : { false, true }) {
        const Frustum f = Frustum::FromMatrix(PerspectiveVP(zo), zo);
        // Точки рядом с near (1.5 и 0.9 от камеры): ближняя плоскость по неверной
        // конвенции съехала бы на середину глубины (GL) или за камеру (0..1).
        CHECK_MSG(f.Contains({ 0, 0, 8.5f }), "point just beyond near is visible");
        CHECK_MSG(!f.Contains({ 0, 0, 9.1f }), "point between camera and near is clipped (depth convention)");
        CHECK(!f.Contains({ 0, 0, 11.0f }));                         // позади камеры
        CHECK(f.Contains({ 0, 0, -89.0f }) && !f.Contains({ 0, 0, -91.0f }));
        // На дистанции 20: полуширина = 20 * tan(30°) ~= 11.55.
        CHECK(f.Contains({ 11.4f, 0, -10.0f }) && !f.Contains({ 11.7f, 0, -10.0f }));
        CHECK(f.Contains({ 0, -11.4f, -10.0f }) && !f.Contains({ 0, -11.7f, -10.0f }));
        CHECK_NEAR(f.planes[Frustum::kNear].SignedDistance({ 0, 0, 7.0f }), 2.0f, 1e-3f);
    }

    // ---------- AABB ----------
    {
        Graphics::BaseCamera cam(10.0f);
        cam.SetViewport(100, 100);                                   // x, y в [-5, 5]
        cam.SetPosition(Vec3{ 0, 0, 10 });
        const Frustum f = cam.ViewFrustum();
        CHECK(f.Intersects(Box({ 0, 0, 0 }, { 1, 1, 0 })));          // внутри
        CHECK(f.Intersects(Box({ 5.4f, 0, 0 }, { 1, 1, 0 })));       // торчит из-за края
        CHECK(!f.Intersects(Box({ 5.6f, 0, 0 }, { 1, 1, 0 })));      // целиком за краем
        CHECK(f.Intersects(Box({ 0, 0, 0 }, { 100, 100, 100 })));    // больше пирамиды
        CHECK(f.Intersects(Box({ -4.9f, 4.9f, 0 }, { 0, 0, 0 })));   // точка у угла
        CHECK(f.Intersects(Box({ 5.0f, 0, 0 }, { 0, 2, 0 })) == f.Contains({ 5.0f, 0, 0 }));
        const float nan = std::numeric_limits<float>::quiet_NaN();
        CHECK_MSG(f.Intersects(Box({ nan, 0, 0 }, { 1, 1, 1 })), "NaN bounds are drawn, not culled");
    }

    // ---------- повёрнутая perspective-камера ----------
    {
        Graphics::BaseCamera cam;
        cam.SetViewport(160, 90);
        cam.SetPerspective(60.0f, 0.5f, 200.0f).SetPosition(Vec3{ 20, 5, 0 }).LookAt({ 0, 0, 0 });
        const Frustum f = cam.ViewFrustum();
        CHECK(f.Intersects(Box({ 0, 0, 0 }, { 1, 1, 1 })));
        CHECK_MSG(!f.Intersects(Box({ 40, 10, 0 }, { 1, 1, 1 })), "behind a rotated camera");
        CHECK_MSG(!f.Intersects(Box({ 20, 5, -30 }, { 1, 1, 1 })), "to the side of a rotated camera");
        CHECK(f.Intersects(Box({ 20, 5, -30 }, { 2, 2, 62 })));      // длинный бокс через камеру
    }

    // ---------- projectionOverride тоже задаёт пирамиду ----------
    {
        Graphics::BaseCamera cam(10.0f);
        cam.SetViewport(100, 100);
        cam.SetPosition(Vec3{ 0, 0, 10 });
        cam.projectionOverride = Mat4::Ortho(-1, 1, -1, 1, -50, 50);
        const Frustum f = cam.ViewFrustum();
        CHECK(f.Contains({ 0.9f, 0, 0 }) && !f.Contains({ 1.1f, 0, 0 }));
    }
}
