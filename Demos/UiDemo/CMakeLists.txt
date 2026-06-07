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

# Pack source assets/ + cooked .fnt'ы → UiDemo.fres рядом с .exe.
# Исключаем .font (declaration, не нужно в runtime).
fire2d_add_pack(TARGET      DemoUiDemo
                SOURCES     assets "${_cooked}"
                EXCLUDE_EXT .font)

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
