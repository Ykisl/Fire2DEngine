add_executable(TestPhysics src/Main.cpp)
target_link_libraries(TestPhysics PRIVATE Fire2D::Engine)
set_target_properties(TestPhysics PROPERTIES OUTPUT_NAME "PhysicsTests")
