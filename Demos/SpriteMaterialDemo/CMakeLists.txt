add_executable(DemoSpriteMaterialDemo src/Main.cpp)

target_link_libraries(DemoSpriteMaterialDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoSpriteMaterialDemo PROPERTIES OUTPUT_NAME "SpriteMaterialDemo")

if(TARGET Fire2DShaderc)
    # SpriteWave.shader → .fgs в library/ (по дефолту). fire2d_add_pack ниже
    # упакует в SpriteMaterialDemo.fres как entry "SpriteWave" (STRIP_EXT .fgs).
    fire2d_add_shader(TARGET DemoSpriteMaterialDemo
                      SHADER SpriteWave.shader
                      MODE   EXTERNAL)
endif()

# Pack library/ → SpriteMaterialDemo.fres рядом с .exe.
fire2d_add_pack(TARGET DemoSpriteMaterialDemo)
