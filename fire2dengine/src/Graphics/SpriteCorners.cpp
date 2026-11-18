#include "Fire2D/Graphics/SpriteCorners.h"

#include "Fire2D/Graphics/Sprite.h"

namespace Fire2D::Graphics {
using namespace Math;

void ComputeSpriteCorners(const Sprite& s, Vec3 out[4]) {
    // Локальные координаты углов относительно pivot (в мировых единицах).
    const Vec2 pivot = s.size * s.origin;
    const Vec2 local[4] = {
        { -pivot.x,             -pivot.y            },   // bl
        {  s.size.x - pivot.x,  -pivot.y            },   // br
        {  s.size.x - pivot.x,   s.size.y - pivot.y },   // tr
        { -pivot.x,              s.size.y - pivot.y },   // tl
    };

    const Quat& q   = s.rotation;
    const float spZ = s.position.z;
    // Quat fast-path detection. q.x == q.y == 0 → чистый Z-rotation (либо
    // identity если ещё и z==0). Доминирующий случай для 2D-сцен.
    const bool pureZ = (q.x == 0.0f && q.y == 0.0f);

    if (pureZ) {
        // Pure-Z (включая identity): cos/sin из quat-компонент напрямую через
        // double-angle: q = (0, 0, sin(θ/2), cos(θ/2)) → cos(θ) = w²-z²,
        // sin(θ) = 2wz. Никакого std::cos/sin вообще. Identity (z=0, w=1) →
        // c=1, sn=0 → чистый translate. Z плоский (= spZ) - 2D в XY-плоскости.
        const float c  = q.w * q.w - q.z * q.z;
        const float sn = 2.0f * q.w * q.z;
        for (int i = 0; i < 4; ++i) {
            const Vec2 p = local[i];
            out[i] = { c * p.x - sn * p.y + s.position.x,
                       sn * p.x + c * p.y + s.position.y,
                       spZ };
        }
    } else if (s.perspectiveStrength > 0.0f) {
        // LEGACY opt-in (perspectiveStrength > 0): camera-agnostic CPU fake-
        // perspective divide для дешёвого card-flip/coin-spin под ORTHO-камерой.
        // Плоский Z (= spZ). Байт-идентично прежнему поведению. Дефолт ps=0 →
        // этот путь НЕ берётся (см. ветку ниже - настоящая 3D-геометрия).
        const float ps = s.perspectiveStrength;
        for (int i = 0; i < 4; ++i) {
            const Vec3 rot = q * Vec3{ local[i].x, local[i].y, spZ };   // Quat::operator*(Vec3) - rotate
            float denom = 1.0f + rot.z * ps;
            if (denom < 0.05f) denom = 0.05f;
            const float f = 1.0f / denom;
            out[i] = { rot.x * f + s.position.x, rot.y * f + s.position.y, spZ };
        }
    } else {
        // НАСТОЯЩАЯ world-space 3D-геометрия (дефолт, Unity SpriteRenderer):
        // угол = position + q * localOffset, с реальным per-vertex Z. Камера
        // (u_ViewProj) сама даёт перспективу/foreshorten под любым ракурсом -
        // поворот спрайта И поворот камеры складываются корректно. Никакого
        // CPU-фейка. local offset берётся в плоскости спрайта (z=0).
        for (int i = 0; i < 4; ++i) {
            const Vec3 rot = q * Vec3{ local[i].x, local[i].y, 0.0f };
            out[i] = { rot.x + s.position.x, rot.y + s.position.y, rot.z + spZ };
        }
    }
}

} // namespace Fire2D::Graphics
