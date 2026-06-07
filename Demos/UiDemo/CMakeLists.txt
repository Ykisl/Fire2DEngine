add_executable(DemoUiDemo src/Main.cpp)
target_link_libraries(DemoUiDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoUiDemo PROPERTIES OUTPUT_NAME "UiDemo")

# Cooked-assets dir для intermediate artefacts (.fnt, в будущем .texture).
# Fire2DPackc мерж'ит его с assets/ source-папкой в один .fres bundle.
set(_cooked "${CMAKE_CURRENT_BINARY_DIR}/cooked-assets")

# Декларативный font asset (assets/SegoeUI.font) пёкется Fire2DFontc'ом
# при билде в <cooked>/SegoeUI.fnt. На non-Windows нужно подменить `source`
# в самом asset'е, путь к Segoe-UI там абсолютный.
if(WIN32)
    fire2d_add_font(TARGET     DemoUiDemo
                    ASSET      assets/SegoeUI.font
                    OUTPUT_DIR "${_cooked}")
endif()

# Bulk-bake assets/Sprites/*.png → <cooked>/Sprites/*.texture с mipmaps.
# AtlasSrc/ исключаем — этот PNG'ы идут только в .spriteatlas.
fire2d_add_textures(TARGET     DemoUiDemo
                    SOURCE_DIR assets
                    OUTPUT_DIR "${_cooked}"
                    MIPMAPS
                    EXCLUDE    "AtlasSrc/")

# Bake .spriteatlas → .fsa + _atlas.texture в cooked/.
fire2d_add_spriteatlases(TARGET     DemoUiDemo
                          SOURCE_DIR assets
                          OUTPUT_DIR "${_cooked}")

# Text manifest → binary .fam.
fire2d_add_manifest(TARGET     DemoUiDemo
                    ASSET      assets/main.manifest
                    OUTPUT_DIR "${_cooked}")

# Pack source assets/ (non-source) + cooked → UiDemo.fres рядом с .exe.
# Исключаем source-форматы (raw PNG, .font, .manifest, .spriteatlas) —
# в .fres идут только cooked artefacts (.fnt / .texture / .fam / .fsa).
fire2d_add_pack(TARGET      DemoUiDemo
                SOURCES     assets "${_cooked}"
                EXCLUDE_EXT .font .manifest .spriteatlas
                            .png .jpg .jpeg .tga .bmp)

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
