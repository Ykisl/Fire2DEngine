// Sprite world-space geometry (Unity-parity). SpriteBatch строит угол quad'а как
// corner = position + rotation * localOffset с РЕАЛЬНЫМ per-vertex Z, проекцию
// делает камера (u_ViewProj). Headless здесь пинит математику, на которой держится
// фикс (Quat-поворот offset'а даёт настоящий Z-сдвиг) + дефолты perspectiveStrength
// (0 = настоящая 3D-геометрия, не camera-agnostic CPU-фейк). Реальная отрисовка/
// foreshortening под перспективой - в RenderTests (GLES3) + визуально в демках.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/Sprite.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Vec3.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/UI/Image.h>
#include <Fire2D/UI/NineSlice.h>

#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

void RunSpriteGeometryTests() {
    Test::Suite s("SpriteGeometry");

    // Дефолты perspectiveStrength: world-спрайт = 0 (настоящая 3D-геометрия,
    // Unity SpriteRenderer); UI Image = 1.0 (ortho screen-space card-flip - real
    // geometry под ortho клипалась бы). >0 = LEGACY ortho fake-divide.
    CHECK(Graphics::Sprite{}.perspectiveStrength == 0.0f);
    CHECK(SpriteRenderer{}.perspectiveStrength == 0.0f);
    CHECK(UI::Image{}.perspectiveStrength == 1.0f);

    // Pure-Z поворот (2D player aim / spin): offset остаётся в XY-плоскости
    // (z == 0) → fast-path плоский quad, как в чистом 2D.
    {
        const Quat qz = Quat::FromAxisAngle(Vec3{ 0, 0, 1 }, 1.0f); // 1 rad about Z
        const Vec3 r  = qz * Vec3{ 0.5f, 0.0f, 0.0f };
        CHECK_NEAR(r.z, 0.0f, 1e-5f);
    }

    // Yaw (Y-axis, card-flip): X-offset угла уходит в РЕАЛЬНЫЙ Z - это и есть
    // world-space меш (SpriteBatch: corner = pos + q*offset, per-vertex Z).
    // 90° → edge-on: X коллапсирует, |Z| ≈ полуразмер.
    {
        const Quat qy = Quat::FromAxisAngle(Vec3{ 0, 1, 0 }, 1.5707963f); // 90°
        const Vec3 r  = qy * Vec3{ 0.5f, 0.0f, 0.0f };
        CHECK(std::fabs(r.z) > 0.4f);     // реальный Z-сдвиг (НЕ плоский)
        CHECK_NEAR(r.x, 0.0f, 1e-4f);     // edge-on
    }

    // Pitch (X-axis): Y-offset уходит в реальный Z (симметрично yaw).
    {
        const Quat qx = Quat::FromAxisAngle(Vec3{ 1, 0, 0 }, 1.5707963f); // 90°
        const Vec3 r  = qx * Vec3{ 0.0f, 0.5f, 0.0f };
        CHECK(std::fabs(r.z) > 0.4f);
        CHECK_NEAR(r.y, 0.0f, 1e-4f);
    }

    // Identity → offset не трогается (плоский 2D quad, byte-identical 2D-пути).
    {
        const Vec3 r = Quat::Identity() * Vec3{ 0.5f, -0.5f, 0.0f };
        CHECK_NEAR(r.x,  0.5f, 1e-6f);
        CHECK_NEAR(r.y, -0.5f, 1e-6f);
        CHECK_NEAR(r.z,  0.0f, 1e-6f);
    }

    const auto patches = UI::MakeNineSlicePatches(
        { 10, 20, 200, 100 }, { 0.1f, 0.2f, 0.6f, 0.5f },
        { 120, 80 }, { 12, 8, 16, 10 });
    CHECK_NEAR(patches[0].target.x, 10, 1e-5f);
    CHECK_NEAR(patches[0].target.y, 20, 1e-5f);
    CHECK_NEAR(patches[0].target.width, 12, 1e-5f);
    CHECK_NEAR(patches[0].target.height, 8, 1e-5f);
    CHECK_NEAR(patches[0].uv.y, 0.65f, 1e-5f); // target bottom -> source bottom
    CHECK_NEAR(patches[0].uv.width, 0.06f, 1e-5f);
    CHECK_NEAR(patches[4].target.width, 172, 1e-5f);
    CHECK_NEAR(patches[4].target.height, 82, 1e-5f);
    CHECK_NEAR(patches[4].uv.y, 0.2625f, 1e-5f);
    CHECK_NEAR(patches[8].target.x, 194, 1e-5f);
    CHECK_NEAR(patches[8].target.y, 110, 1e-5f);
    CHECK_NEAR(patches[8].uv.x, 0.62f, 1e-5f);
    CHECK_NEAR(patches[8].uv.y, 0.2f, 1e-5f);

    const auto withoutCenter = UI::MakeNineSlicePatches(
        { 0, 0, 100, 50 }, { 0, 0, 1, 1 }, { 32, 32 }, { 4, 4, 4, 4 }, 1.0f, false);
    CHECK_NEAR(withoutCenter[4].target.width, 0, 1e-6f);
    CHECK_NEAR(withoutCenter[4].uv.width, 0, 1e-6f);

    const auto scaled = UI::MakeNineSlicePatches(
        { 0, 0, 200, 100 }, { 0, 0, 1, 1 }, { 32, 32 }, { 4, 4, 4, 4 }, 2.0f);
    CHECK_NEAR(scaled[0].target.width, 8, 1e-5f);
    CHECK_NEAR(scaled[0].target.height, 8, 1e-5f);

    const auto fitted = UI::MakeNineSlicePatches(
        { 0, 0, 10, 10 }, { 0, 0, 1, 1 }, { 32, 32 }, { 6, 6, 6, 6 });
    CHECK_NEAR(fitted[0].target.width, 5, 1e-4f);
    CHECK_NEAR(fitted[0].target.height, 5, 1e-4f);
    CHECK_NEAR(fitted[4].target.width, 0, 1e-4f);
}
