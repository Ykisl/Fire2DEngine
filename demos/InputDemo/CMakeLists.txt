add_executable(DemoInputDemo src/Main.cpp)
target_link_libraries(DemoInputDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoInputDemo PROPERTIES OUTPUT_NAME "InputDemo")

# Шрифты - системные TTF (Windows): Ui (Segoe UI) и Mono (Consolas), SDF.
if(WIN32)
    fire2d_add_font(TARGET DemoInputDemo ASSET assets/Fonts/Ui.font   REL_DIR Fonts)
    fire2d_add_font(TARGET DemoInputDemo ASSET assets/Fonts/Mono.font REL_DIR Fonts)
endif()
fire2d_add_assets(TARGET DemoInputDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoInputDemo)

if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoInputDemo DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoInputDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoInputDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoInputDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
