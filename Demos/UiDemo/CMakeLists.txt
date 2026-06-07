add_executable(DemoUiDemo src/Main.cpp)
target_link_libraries(DemoUiDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoUiDemo PROPERTIES OUTPUT_NAME "UiDemo")

# Декларативный font asset (assets/SegoeUI.font) пёкется Fire2DFontc'ом
# при билде в bin/SegoeUI.fnt. На non-Windows нужно подменить `source`
# в самом asset'е, путь к Segoe-UI там абсолютный.
if(WIN32)
    fire2d_add_font(TARGET DemoUiDemo
                    ASSET  assets/SegoeUI.font)
endif()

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
