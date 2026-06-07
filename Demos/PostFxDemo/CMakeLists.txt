add_executable(DemoPostFxDemo src/Main.cpp)

target_link_libraries(DemoPostFxDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoPostFxDemo PROPERTIES OUTPUT_NAME "PostFxDemo")

if(TARGET Fire2DShaderc)
    # .shader → .fgs в Library/ (по дефолту). fire2d_add_pack ниже
    # упакует в PostFxDemo.fres как entry "PostFx" (STRIP_EXT .fgs).
    fire2d_add_shader(TARGET DemoPostFxDemo
                      SHADER Demos/PostFxDemo/PostFx.shader
                      MODE   EXTERNAL)
endif()

# Pack Library/ → PostFxDemo.fres рядом с .exe. FIRE2D_PACK_DEPS auto-wires
# build order: shader-gen → pack.
fire2d_add_pack(TARGET DemoPostFxDemo)
