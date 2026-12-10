add_executable(TestSceneSerialization
    src/Main.cpp
    src/SceneSerializationTests.cpp
)
target_include_directories(TestSceneSerialization PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestSceneSerialization PRIVATE
    Fire2D::SceneSerialization
    Fire2D::Iris
)
set_target_properties(TestSceneSerialization PROPERTIES OUTPUT_NAME "SceneSerializationTests")
