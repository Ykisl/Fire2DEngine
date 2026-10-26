// GPU Instancing (Phase 2) - headless регрессионные проверки.
//
// Покрывает (без GL):
//   • InstanceConstantsLayout: размер ровно 1024*64=65536 байт, mat4 = 64 байт.
//   • kMaxInstancesPerBatch == 1024 (mirror C++ vs HLSL injection).
//   • kInstanceConstantsBinding == 2 (binding follows Engine=0 / Material=1).
//   • Chunking arithmetic: ceil(N / kMaxInstancesPerBatch) даёт ожидаемое
//     число chunk'ов для типичных размеров (1, 1023, 1024, 1025, 5000, и т.д.).
//   • Mat4 per-instance arithmetic: TRS-композиция через Mat4 даёт ожидаемую
//     world-позицию когда применена к локальной точке.
//
// Pixel/GL-уровень verification - визуально в InstancingDemo.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/InstanceConstants.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Vec3.h>
#include <Fire2D/Math/Vec4.h>

#include <cmath>
#include <cstddef>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Утилита: вычислить количество chunk'ов для total instances.
std::size_t ExpectedChunks(std::size_t total) {
    const std::size_t k = (std::size_t)Graphics::kMaxInstancesPerBatch;
    return (total + k - 1) / k;
}

} // namespace

void RunInstancingTests() {
    Test::Suite s("Instancing");

    // ---------- Layout constraints (mirror C++ vs HLSL injection) ----------
    // static_assert в InstanceConstants.h гейтит компиляцию. Runtime CHECK
    // даёт явную регрессию + читаемое имя в test output'е.
    CHECK(sizeof(Mat4) == 64);  // sanity: column-major 4x4 float32
    CHECK(Graphics::kMaxInstancesPerBatch == 1024);
    CHECK(Graphics::kInstanceConstantsBinding == 2);
    CHECK(sizeof(Graphics::InstanceConstantsLayout) == 1024u * 64u);
    CHECK(sizeof(Graphics::InstanceConstantsLayout) == 65536u);
    // offsetof первого элемента массива должен быть 0 (нет padding'а).
    CHECK(offsetof(Graphics::InstanceConstantsLayout, u_InstanceModels) == 0);

    // ---------- Chunking arithmetic ----------
    // Граничные и типичные значения. Auto-chunking в Graphics::DrawMeshInstanced
    // итерирует chunk'и по этой формуле.
    CHECK(ExpectedChunks(0)     == 0);
    CHECK(ExpectedChunks(1)     == 1);
    CHECK(ExpectedChunks(1023)  == 1);
    CHECK(ExpectedChunks(1024)  == 1);   // ровно один chunk
    CHECK(ExpectedChunks(1025)  == 2);   // на 1 больше → второй chunk
    CHECK(ExpectedChunks(2048)  == 2);
    CHECK(ExpectedChunks(4913)  == 5);   // InstancingDemo: 17×17×17 = 4913
    CHECK(ExpectedChunks(5000)  == 5);   // 4096 + 904
    CHECK(ExpectedChunks(5120)  == 5);   // ровно
    CHECK(ExpectedChunks(5121)  == 6);

    // ---------- Mat4 TRS-композиция корректна для per-instance модели ----------
    // Game-side формирует Mat4 для каждого instance'а. Проверка: применение
    // к локальной точке (0,0,0) даёт translation; к (1,0,0) даёт T + rotated.
    {
        const Vec3 origin = { 5.0f, 3.0f, -2.0f };
        const Mat4 T = Mat4::Translation(origin);
        const Mat4 R = Mat4::RotationY(3.14159265f * 0.5f);  // 90° вокруг Y
        const Mat4 M = T * R;

        // M * (0,0,0,1) - чистый translate
        const Vec4 p0 = M * Vec4{ 0, 0, 0, 1 };
        CHECK_NEAR(p0.x, origin.x, 1e-5);
        CHECK_NEAR(p0.y, origin.y, 1e-5);
        CHECK_NEAR(p0.z, origin.z, 1e-5);
        CHECK_NEAR(p0.w, 1.0f,     1e-5);

        // M * (1,0,0,1) - 90° rotation вокруг Y: (1,0,0) → (0,0,-1), плюс T.
        const Vec4 p1 = M * Vec4{ 1, 0, 0, 1 };
        CHECK_NEAR(p1.x, origin.x + 0.0f,  1e-4);
        CHECK_NEAR(p1.y, origin.y + 0.0f,  1e-4);
        CHECK_NEAR(p1.z, origin.z + -1.0f, 1e-4);
    }

    // ---------- Grid InstancingDemo (sanity check на конкретном sample-grid'е) ----------
    // Проверяет: 17x17x17 = 4913 instances действительно генерирует ожидаемые
    // позиции (corner instance) - это та логика game-side в InstancingDemo.
    {
        constexpr int kSide = 17;
        constexpr float kSpacing = 1.0f;
        const float kHalf = (kSide - 1) * 0.5f * kSpacing;   // (17-1)/2 = 8
        CHECK_NEAR(kHalf, 8.0f, 1e-6);

        // Угол min (x=0,y=0,z=0) → (-8, -8, -8); угол max (16,16,16) → (8,8,8).
        const Vec3 cornerMin = { 0 * kSpacing - kHalf, 0 - kHalf, 0 - kHalf };
        const Vec3 cornerMax = { (kSide-1) * kSpacing - kHalf,
                                  (kSide-1) - kHalf,
                                  (kSide-1) - kHalf };
        CHECK_NEAR(cornerMin.x, -8.0f, 1e-6);
        CHECK_NEAR(cornerMax.x, +8.0f, 1e-6);

        const std::size_t total = (std::size_t)(kSide * kSide * kSide);
        CHECK(total == 4913u);
        CHECK(ExpectedChunks(total) == 5u);  // 4×1024 + 1×817
    }
}
