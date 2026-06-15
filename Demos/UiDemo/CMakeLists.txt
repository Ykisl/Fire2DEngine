add_executable(DemoUiDemo src/Main.cpp)
target_link_libraries(DemoUiDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoUiDemo PROPERTIES OUTPUT_NAME "UiDemo")

# === Asset pipeline через fire2d_add_assets (umbrella scanner) ===
#
# fire2d_add_assets recursively сканит assets/ и dispatch'ит cooker'ы по
# расширению + опционально читает .meta sibling-файлы для per-file overrides.
# Mips/SRGB/PREMUL/skip-mode задаются через .meta (см. SegoeUI.font.meta,
# Sprites/TestCircle.png.meta как примеры).
# AtlasSrc/ исключаем regex'ом - эти PNG'ы консумятся через shapes.spriteatlas,
# не cook'аются как standalone textures.
#
# SegoeUI.font: на Windows cook'ается explicit'ом (Windows-абсолютный путь к
# segoeui.ttf); на других платформах SegoeUI.font.meta { pack skip } делает
# fire2d_add_assets no-op для этого файла.
if(WIN32)
    fire2d_add_font(TARGET DemoUiDemo ASSET assets/SegoeUI.font)
endif()

fire2d_add_assets(TARGET     DemoUiDemo
                  SOURCE_DIR assets
                  EXCLUDE    "AtlasSrc/")

# fire2d_add_pack: SOURCES default = library/ (куда assets всё положил).
# fire2d_add_assets выставил FIRE2D_ASSETS_HANDLED на target → pack skip'ает
# default safety-net EXCLUDE_EXT (всё уже отфильтровано на assets-этапе).
fire2d_add_pack(TARGET DemoUiDemo)

# Иконка приложения. Без ICON = дефолтная иконка движка (демонстрация хелпера):
# на Windows пёчёт .ico/.rc (иконка .exe в Explorer) + window-override.
fire2d_add_icon(TARGET DemoUiDemo)

if(EMSCRIPTEN)
    set_target_properties(DemoUiDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoUiDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoUiDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
