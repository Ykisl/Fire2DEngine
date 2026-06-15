add_executable(DemoWaterDemo src/Main.cpp)

target_link_libraries(DemoWaterDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoWaterDemo PROPERTIES OUTPUT_NAME "WaterDemo")

if(TARGET Fire2DShaderc)
    # Water.shader → .fgs в library/ (по дефолту). #include "PostFx.hlsli"
    # резолвится кукером рядом с шейдером. fire2d_add_pack ниже упакует в
    # WaterDemo.fres как entry "Water" (STRIP_EXT .fgs).
    fire2d_add_shader(TARGET DemoWaterDemo
                      SHADER Water.shader
                      MODE   EXTERNAL)
endif()

# Pack library/ → WaterDemo.fres рядом с .exe. FIRE2D_PACK_DEPS auto-wires
# build order: shader-gen → pack.
fire2d_add_pack(TARGET DemoWaterDemo)
