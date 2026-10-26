add_executable(TestRender
    src/Main.cpp
)
target_include_directories(TestRender PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestRender PRIVATE Fire2D::Engine)
set_target_properties(TestRender PROPERTIES OUTPUT_NAME "RenderTests")
