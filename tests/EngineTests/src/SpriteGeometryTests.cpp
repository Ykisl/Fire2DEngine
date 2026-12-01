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
}
