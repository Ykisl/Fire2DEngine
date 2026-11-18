add_executable(DemoActionsDemo src/Main.cpp)
target_link_libraries(DemoActionsDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoActionsDemo PROPERTIES OUTPUT_NAME "ActionsDemo")

# Шрифт - системный TTF (Windows): Ui (Segoe UI), SDF.
if(WIN32)
    fire2d_add_font(TARGET DemoActionsDemo ASSET assets/Fonts/Ui.font   REL_DIR Fonts)
endif()
fire2d_add_assets(TARGET DemoActionsDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoActionsDemo)

if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoActionsDemo DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoActionsDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoActionsDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoActionsDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
