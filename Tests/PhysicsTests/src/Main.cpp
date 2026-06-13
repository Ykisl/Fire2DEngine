// PhysicsTests - регрессионные тесты физики. Headless (без окна и GL).
//
// Запуск: cmake --build ... --target TestPhysics && bin/PhysicsTests.exe
// Возвращает количество failures (0 = всё зелёное) - готово для CI.
//
// Suites (по файлу на подсистему):
//   TilemapSweepTests - capsule/AABB sweep против tile grid (включая
//                       регрессии adversarial review, см. c4043f2)
//   ShapeSweepTests   - sweep против Box/Circle/Polygon коллайдеров
//   RigidbodyTests    - dynamics solver (gravity/restitution/friction/stack)
//   QueryTests        - Raycast/RaycastAll/Overlap*
//   EdgeCaseTests     - negative tiles, moved tilemap, offset, determinism
//
// Гоняй после любых изменений в Physics/ или Tilemap collision-коде.

#include "TestUtil.h"

namespace TestUtil {
int g_Failures = 0;
}

int main(int, char**) {
    RunTilemapSweepTests();
    RunShapeSweepTests();
    RunRigidbodyTests();
    RunQueryTests();
    RunEdgeCaseTests();
    RunSlopeTests();
    RunRaycastTilemapTests();
    RunRigidbodyTilemapTests();
    RunCeilingSteepTests();
    RunOneWayTests();

    std::printf("\n%s: %d failures\n",
                TestUtil::g_Failures ? "RESULT" : "ALL PASS",
                TestUtil::g_Failures);
    return TestUtil::g_Failures;
}
