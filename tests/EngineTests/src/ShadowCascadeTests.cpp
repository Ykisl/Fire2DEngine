// Каскады карты теней (Graphics::ComputeShadowCascades / ShadowAtlasLayout):
// срез пирамиды камеры целиком внутри сферы выбора каскада, сфера не зависит
// от поворота камеры, центр - на сетке текселей света, атлас - плитки.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/ShadowCascades.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Quat.h>

#include <array>
#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

using Cascades = std::array<Graphics::ShadowCascade, Graphics::kMaxShadowCascades>;

// Все 8 углов среза [n, f] перспективной камеры - в сфере выбора каскада.
bool SliceInside(const Graphics::BaseCamera& cam, const Graphics::ShadowCascade& c) {
    const float t = std::tan(cam.fov * 0.5f), a = cam.Aspect();
    for (float d : { c.nearDistance, c.farDistance }) {
        for (float sx : { -1.0f, 1.0f }) {
            for (float sy : { -1.0f, 1.0f }) {
                const Vec3 local{ sx * d * t * a, sy * d * t, -d };
                const Vec3 p = cam.Position() + cam.Rotation() * local;
                if (Length(p - c.center) > c.selectRadius + 1e-4f) return false;
            }
        }
    }
    return true;
}

} // namespace

void RunShadowCascadeTests() {
    Test::Suite s("ShadowCascades");

    Graphics::BaseCamera cam;
    cam.SetPerspective(60.0f, 0.1f, 500.0f);
    cam.SetViewport(1600, 900);
    cam.SetPosition(Vec3{ 3.0f, 2.0f, 8.0f }).LookAt({ 0.0f, 1.0f, 0.0f });
    const Quat sun = Quat::LookRotation(Normalize(Vec3{ 0.4f, -1.0f, -0.3f }));

    Graphics::ShadowCascadeSettings set;
    set.shadowDistance = 20.0f;
    set.resolution     = 1024;

    // ---------- Число каскадов, границы срезов ----------
    {
        Cascades c{};
        for (auto [asked, got] : { std::pair{ 0, 1 }, { 1, 1 }, { 2, 2 }, { 3, 2 }, { 4, 4 }, { 9, 4 } }) {
            set.cascadeCount = asked;
            CHECK(Graphics::ComputeShadowCascades(cam, sun, set, c) == got);
        }
        set.cascadeCount = 4;
        const int n = Graphics::ComputeShadowCascades(cam, sun, set, c);
        CHECK_NEAR(c[0].nearDistance, 0.1f, 1e-5f);
        CHECK_NEAR(c[0].farDistance, 0.067f * 20.0f, 1e-4f);
        CHECK_NEAR(c[size_t(n - 1)].farDistance, 20.0f, 1e-4f);
        bool contiguous = true;
        for (int i = 1; i < n; ++i) contiguous = contiguous && c[size_t(i)].nearDistance == c[size_t(i - 1)].farDistance;
        CHECK_MSG(contiguous, "slices are contiguous");
    }

    // ---------- Срез внутри сферы выбора; сфера внутри ортокамеры ----------
    {
        Cascades c{};
        const int n = Graphics::ComputeShadowCascades(cam, sun, set, c);
        bool inside = true, fits = true, grows = true;
        for (int i = 0; i < n; ++i) {
            inside = inside && SliceInside(cam, c[size_t(i)]);
            fits   = fits && c[size_t(i)].selectRadius + 2.0f * c[size_t(i)].texelSize <= c[size_t(i)].halfSize;
            if (i > 0) grows = grows && c[size_t(i)].halfSize > c[size_t(i - 1)].halfSize;
            CHECK_NEAR(c[size_t(i)].texelSize, 2.0f * c[size_t(i)].halfSize / 1024.0f, 1e-5f);
        }
        CHECK_MSG(inside, "every slice corner is inside its cascade's selection sphere");
        CHECK_MSG(fits, "selection sphere + 3x3 filter stay inside the tile");
        CHECK_MSG(grows, "farther cascades are larger");
    }

    // ---------- Поворот камеры не меняет размер каскадов ----------
    {
        Cascades a{}, b{};
        Graphics::ComputeShadowCascades(cam, sun, set, a);
        Graphics::BaseCamera turned = cam;
        turned.SetRotation(Quat::Euler(10.0f, 70.0f, 5.0f));
        Graphics::ComputeShadowCascades(turned, sun, set, b);
        bool same = true;
        for (int i = 0; i < 4; ++i) same = same && std::abs(a[size_t(i)].halfSize - b[size_t(i)].halfSize) < 1e-5f;
        CHECK_MSG(same, "cascade size does not depend on camera rotation (no shimmering when turning)");
    }

    // ---------- Центр на сетке текселей света ----------
    {
        Cascades c{};
        Graphics::ComputeShadowCascades(cam, sun, set, c);
        bool snapped = true;
        for (int i = 0; i < 4; ++i) {
            const Vec3 lc = sun.Conjugate() * c[size_t(i)].center;
            const float t = c[size_t(i)].texelSize;
            snapped = snapped && std::abs(lc.x / t - std::round(lc.x / t)) < 1e-2f
                              && std::abs(lc.y / t - std::round(lc.y / t)) < 1e-2f;
        }
        CHECK_MSG(snapped, "cascade centers sit on whole light-space texels");

        // Сдвиг камеры на долю текселя поперёк света - центр не двигается или
        // прыгает ровно на тексель.
        Graphics::BaseCamera moved = cam;
        moved.SetPosition(cam.Position() + sun * Vec3{ c[0].texelSize * 0.3f, 0.0f, 0.0f });
        Cascades m{};
        Graphics::ComputeShadowCascades(moved, sun, set, m);
        const Vec3  d = sun.Conjugate() * (m[0].center - c[0].center);
        const float steps = d.x / c[0].texelSize;
        CHECK_MSG(std::abs(steps - std::round(steps)) < 1e-2f, "moving the camera moves cascades by whole texels");
    }

    // ---------- Ортокамера ----------
    {
        Graphics::BaseCamera ortho;
        ortho.SetOrthographic(4.0f);
        ortho.SetViewport(64, 64);
        ortho.SetPosition(Vec3{ 0.0f, 5.0f, 0.0f });
        ortho.SetRotation(Quat::Euler(-90.0f, 0.0f, 0.0f));
        set.cascadeCount = 1;
        Cascades c{};
        CHECK(Graphics::ComputeShadowCascades(ortho, sun, set, c) == 1);
        // Срез [0, 20] вдоль взгляда, поперёк - 2 x 2: радиус >= sqrt(10^2 + 2^2 + 2^2).
        CHECK(c[0].selectRadius >= std::sqrt(108.0f) - 1e-3f);
        CHECK_NEAR(c[0].nearDistance, 0.0f, 1e-6f);
        set.cascadeCount = 4;
    }

    // ---------- Атлас ----------
    {
        const auto one  = Graphics::MakeShadowAtlasLayout(1, 2048);
        const auto two  = Graphics::MakeShadowAtlasLayout(2, 2048);
        const auto four = Graphics::MakeShadowAtlasLayout(4, 1024);
        CHECK(one.Width() == 2048 && one.Height() == 2048);
        CHECK(two.Width() == 4096 && two.Height() == 2048);
        CHECK(four.Width() == 2048 && four.Height() == 2048);
        const RHI::Viewport v3 = four.TileViewport(3);
        CHECK(v3.x == 1024 && v3.y == 1024 && v3.width == 1024 && v3.height == 1024);

        // Клип (-1,-1) / (1,1) -> углы плитки; глубина: GL [-1,1] и D3D [0,1] -> [0,1].
        const Mat4 gl = four.ClipToAtlas(1, false);
        const Vec4 lo = gl * Vec4{ -1.0f, -1.0f, -1.0f, 1.0f };
        const Vec4 hi = gl * Vec4{  1.0f,  1.0f,  1.0f, 1.0f };
        CHECK_NEAR(lo.x, 0.5f, 1e-6f); CHECK_NEAR(lo.y, 0.0f, 1e-6f); CHECK_NEAR(lo.z, 0.0f, 1e-6f);
        CHECK_NEAR(hi.x, 1.0f, 1e-6f); CHECK_NEAR(hi.y, 0.5f, 1e-6f); CHECK_NEAR(hi.z, 1.0f, 1e-6f);
        const Mat4 d3d = four.ClipToAtlas(2, true);
        const Vec4 mid = d3d * Vec4{ 0.0f, 0.0f, 0.25f, 1.0f };
        CHECK_NEAR(mid.x, 0.25f, 1e-6f); CHECK_NEAR(mid.y, 0.75f, 1e-6f); CHECK_NEAR(mid.z, 0.25f, 1e-6f);
    }
}
