add_executable(DemoSpriteMaterialDemo src/Main.cpp)

target_link_libraries(DemoSpriteMaterialDemo PRIVATE Fire2D::Engine)

set_target_properties(DemoSpriteMaterialDemo PROPERTIES OUTPUT_NAME "SpriteMaterialDemo")

# === LOW-LEVEL EXPLICIT pattern (reference example) ===
#
# Здесь используется explicit fire2d_add_shader вместо umbrella
# fire2d_add_assets. UiDemo показывает противоположный (umbrella) подход:
#   fire2d_add_assets(TARGET DemoUiDemo SOURCE_DIR assets EXCLUDE ...)
#
# Когда брать explicit:
#   - Нужен полный контроль над cooker-args (MODE EMBED/EXTERNAL, OUTPUT_DIR)
#   - Одиночный asset вне assets/ folder convention'и
#   - Хочется явный dep-граф в CMakeLists, без "auto-magic" сканинга
# Когда брать umbrella (fire2d_add_assets):
#   - Стандартный layout: assets/ с PNG'ами/шрифтами/атласами/манифестами
#   - Per-file overrides задаются через `.meta` siblings (`pack raw`,
#     `pack skip`, `srgb true`, `mipmaps true` и т.п.)
#   - Меньше boilerplate в CMakeLists

if(TARGET Fire2DShaderc)
    # SpriteWave.shader → .fgs в library/ (по дефолту). fire2d_add_pack ниже
    # упакует в SpriteMaterialDemo.fres как entry "SpriteWave" (STRIP_EXT .fgs).
    fire2d_add_shader(TARGET DemoSpriteMaterialDemo
                      SHADER SpriteWave.shader
                      MODE   EXTERNAL)
endif()

# Pack library/ → SpriteMaterialDemo.fres рядом с .exe.
fire2d_add_pack(TARGET DemoSpriteMaterialDemo)
