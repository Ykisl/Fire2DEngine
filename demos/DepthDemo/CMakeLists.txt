add_executable(DemoDepthDemo src/Main.cpp)

target_link_libraries(DemoDepthDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoDepthDemo PROPERTIES OUTPUT_NAME "DepthDemo")

if(TARGET Fire2DShaderc)
    # DepthFade.shader -> .fgs в library/. fire2d_add_pack ниже упакует в
    # DepthDemo.fres как entry "DepthFade" (STRIP_EXT .fgs). Шейдер ссылается на
    # _CameraDepthTexture + LinearEyeDepth -> Fire2DShaderc инжектит depth-хелперы.
    fire2d_add_shader(TARGET DemoDepthDemo
                      SHADER DepthFade.shader
                      MODE   EXTERNAL)
    # DepthVisualize.shader - debug post-fx "показать только глубину" (key 2).
    # #include "PostFx.hlsli" резолвится кукером рядом с шейдером.
    fire2d_add_shader(TARGET DemoDepthDemo
                      SHADER DepthVisualize.shader
                      MODE   EXTERNAL)
endif()

# Pack library/ -> DepthDemo.fres рядом с .exe.
fire2d_add_pack(TARGET DemoDepthDemo)
