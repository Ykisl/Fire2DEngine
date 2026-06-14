add_executable(DemoUiDemo src/Main.cpp)
target_link_libraries(DemoUiDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoUiDemo PROPERTIES OUTPUT_NAME "UiDemo")

# Все cooked-артефакты пишутся в Library/ по дефолту (см. cmake/Fire2D*.cmake).
# fire2d_add_pack автоматом подбирает их через target property FIRE2D_PACK_DEPS.

# Декларативный font asset (assets/SegoeUI.font) → Library/SegoeUI.fnt.
# Source ссылка на segoeui.ttf - Windows-абсолютный путь, поэтому только под Win.
if(WIN32)
    fire2d_add_font(TARGET DemoUiDemo
                    ASSET  assets/SegoeUI.font)
endif()

# Bulk-bake assets/Sprites/*.png → Library/Sprites/*.ftex с mipmaps.
# AtlasSrc/ исключаем - этот PNG'ы идут только в .spriteatlas.
fire2d_add_textures(TARGET     DemoUiDemo
                    SOURCE_DIR assets
                    MIPMAPS
                    EXCLUDE    "AtlasSrc/")

# Bake .spriteatlas → .fsa + _atlas.ftex.
fire2d_add_spriteatlases(TARGET     DemoUiDemo
                          SOURCE_DIR assets)

# Text manifest → binary .fam.
fire2d_add_manifest(TARGET DemoUiDemo
                    ASSET  assets/main.manifest)

# Pack: SOURCES = Library/ (cooked) + assets (для не-cooked файлов типа .ogg).
# EXCLUDE_EXT отсекает source-форматы из assets/ - в .fres попадают только
# cooked artefacts (.fnt/.ftex/.fam/.fsa) + raw assets (audio и т.п.).
fire2d_add_pack(TARGET  DemoUiDemo
                SOURCES "${CMAKE_CURRENT_BINARY_DIR}/Library" assets
                EXCLUDE_EXT .font .manifest .spriteatlas
                            .png .jpg .jpeg .tga .bmp)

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
