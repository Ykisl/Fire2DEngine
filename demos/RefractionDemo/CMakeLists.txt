add_executable(DemoRefractionDemo src/Main.cpp)

target_link_libraries(DemoRefractionDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoRefractionDemo PROPERTIES OUTPUT_NAME "RefractionDemo")

# OpaqueSprite.shader -> .fgs (EXTERNAL), упакуется в RefractionDemo.fres как
# entry "OpaqueSprite" (STRIP_EXT .fgs). Refraction-шейдер - built-in движка
# (BuiltinShaders::Refraction()), отдельно паковать не нужно.
if(TARGET Fire2DShaderc)
    fire2d_add_shader(TARGET DemoRefractionDemo
                      SHADER OpaqueSprite.shader
                      MODE   EXTERNAL)
endif()

fire2d_add_pack(TARGET DemoRefractionDemo)
