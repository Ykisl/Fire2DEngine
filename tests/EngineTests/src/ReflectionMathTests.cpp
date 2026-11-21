// Математика плоского отражения: Mat4::Reflection, BaseCamera::
// CalculateObliqueMatrix (Lengyel), worldToCameraOverride + IsMirrored.
// Без устройства - NDC-конвенция GL ([-1,1]); D3D ([0,1]) - RenderTests.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Quat.h>

#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

void RunReflectionMathTests() {
    Test::Suite s("ReflectionMath");

    // ---------- Отражение плоскостью ----------
    {
        // Пол y = 0.5: (0, 1, 0, -0.5).
        const Mat4 r = Mat4::Reflection({ 0.0f, 1.0f, 0.0f, -0.5f });
        const Vec4 p = r * Vec4{ 2.0f, 3.0f, -1.0f, 1.0f };
        CHECK_NEAR(p.x, 2.0f, 1e-6f); CHECK_NEAR(p.y, -2.0f, 1e-6f); CHECK_NEAR(p.z, -1.0f, 1e-6f);
        const Vec4 twice = r * p;
        CHECK_NEAR(twice.y, 3.0f, 1e-5f);
        const Vec4 v = r * Vec4{ 0.0f, 1.0f, 0.0f, 0.0f };   // направление
        CHECK_NEAR(v.y, -1.0f, 1e-6f);
    }

    // ---------- Зеркальная камера ----------
    Graphics::BaseCamera cam;
    cam.SetPerspective(60.0f, 0.1f, 100.0f);
    cam.SetViewport(800, 600);
    cam.SetPosition(Vec3{ 0.0f, 2.0f, 5.0f }).LookAt({ 0.0f, 0.0f, 0.0f });
    CHECK(!cam.IsMirrored());
    const Mat4 mirror = Mat4::Reflection({ 0.0f, 1.0f, 0.0f, 0.0f });
    Graphics::BaseCamera refl = cam;
    refl.worldToCameraOverride = cam.View() * mirror;
    CHECK_MSG(refl.IsMirrored(), "view * reflection is a mirror");
    {
        // Точка над полом видна двойником там же, где главная видит её отражение.
        const Vec4 above{ 0.3f, 1.0f, -0.4f, 1.0f };
        const Vec4 a = refl.ViewProjection() * above;
        const Vec4 b = cam.ViewProjection() * (mirror * above);
        CHECK_NEAR(a.x / a.w, b.x / b.w, 1e-4f);
        CHECK_NEAR(a.y / a.w, b.y / b.w, 1e-4f);
    }

    // ---------- Косая ближняя плоскость ----------
    {
        // Плоскость пола в пространстве двойника; видимая сторона - над полом.
        const Vec4 planeWorld{ 0.0f, 1.0f, 0.0f, 0.0f };
        const Vec4 planeCam = Mat4::Inverse(refl.View()).Transposed() * planeWorld;
        CHECK_MSG(planeCam.w < 0.0f, "the mirror camera is on the hidden side of the plane");
        refl.projectionOverride = refl.CalculateObliqueMatrix(planeCam);

        auto ndcZ = [&](Vec3 p) {
            const Vec4 c = refl.ViewProjection() * Vec4{ p.x, p.y, p.z, 1.0f };
            return c.z / c.w;
        };
        // Точки на полу (в кадре) - на ближней плоскости: z_ndc = -1 (GL).
        CHECK_NEAR(ndcZ({ 0.0f, 0.0f, 0.0f }), -1.0f, 1e-3f);
        CHECK_NEAR(ndcZ({ 1.0f, 0.0f, -2.0f }), -1.0f, 1e-3f);
        // Над полом - внутри [-1, 1]; под полом - за ближней плоскостью (отсечено).
        const float up = ndcZ({ 0.0f, 0.5f, 0.0f });
        CHECK_MSG(up > -1.0f && up < 1.0f, "above the mirror is visible");
        CHECK_MSG(ndcZ({ 0.0f, -0.5f, 0.0f }) < -1.0f, "below the mirror is clipped");
        // Без косой плоскости та же точка под полом была бы видна.
        refl.projectionOverride.reset();
        CHECK_MSG(ndcZ({ 0.0f, -0.5f, 0.0f }) > -1.0f, "regular projection would show it");
    }
}
