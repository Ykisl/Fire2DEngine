add_executable(DemoPostFxDemo src/Main.cpp)

target_link_libraries(DemoPostFxDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoPostFxDemo PROPERTIES OUTPUT_NAME "PostFxDemo")

if(TARGET Fire2DShaderc)
    # EXTERNAL — .shader.bin кладётся рядом с PostFxDemo.exe,
    # грузится в runtime через Assets::LoadShader.
    fire2d_add_shader(TARGET DemoPostFxDemo
                      SHADER Demos/PostFxDemo/PostFx.shader
                      MODE   EXTERNAL)
endif()
