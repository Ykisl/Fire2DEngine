add_executable(DemoFontDemo src/Main.cpp)
target_link_libraries(DemoFontDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoFontDemo PROPERTIES OUTPUT_NAME "FontDemo")

# Шрифты - автоматически через fire2d_add_assets:
#   Fonts/PixelFont.font (type bitmap, лист PixelFont.png - исходник шрифта,
#     отдельной текстурой не пакуется) -> fres://Fonts/PixelFont
#   Hud/HudFont.font (type bitmap, гибрид): глифы из атласа Hud/HudSprites.spriteatlas
#     (картинка Hud.png, пиксели не копируются) + Star.png отдельным файлом
#     (не пакуется - он в атласе шрифта) -> fres://Hud/HudFont
#   Fonts/Title.font (type sdf) - системный TTF (Windows), см. Title.font.meta.
if(WIN32)
    fire2d_add_font(TARGET DemoFontDemo ASSET assets/Fonts/Title.font REL_DIR Fonts)
endif()
fire2d_add_assets(TARGET DemoFontDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoFontDemo)

if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoFontDemo DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoFontDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoFontDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoFontDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
