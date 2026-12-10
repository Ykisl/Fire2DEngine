add_executable(TestIris
    src/Main.cpp
    src/IrisTests.cpp
    src/ReflectionTests.cpp
)
target_include_directories(TestIris PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestIris PRIVATE Fire2D::Iris)
set_target_properties(TestIris PROPERTIES OUTPUT_NAME "IrisTests")
