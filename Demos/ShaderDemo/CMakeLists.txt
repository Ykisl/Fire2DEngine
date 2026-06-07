add_executable(DemoShaderDemo src/Main.cpp)

target_link_libraries(DemoShaderDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoShaderDemo PROPERTIES OUTPUT_NAME "ShaderDemo")

# Multi-pass демо-шейдер встраивается прямо в эту демку через --emit-cpp.
if(TARGET Fire2DShaderc)
    fire2d_add_shader(TARGET DemoShaderDemo
                      SHADER Demos/ShaderDemo/Outline.shader)
endif()
