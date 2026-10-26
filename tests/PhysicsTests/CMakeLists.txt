add_executable(TestPhysics
    src/Main.cpp
    src/TilemapSweepTests.cpp
    src/ShapeSweepTests.cpp
    src/RigidbodyTests.cpp
    src/QueryTests.cpp
    src/EdgeCaseTests.cpp
    src/SlopeTests.cpp
    src/RaycastTilemapTests.cpp
    src/RigidbodyTilemapTests.cpp
    src/CeilingSteepTests.cpp
    src/OneWayTests.cpp
)
target_link_libraries(TestPhysics PRIVATE Fire2D::Engine)
set_target_properties(TestPhysics PROPERTIES OUTPUT_NAME "PhysicsTests")
