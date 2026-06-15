add_executable(DemoInstancingDemo src/Main.cpp)
target_link_libraries(DemoInstancingDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoInstancingDemo PROPERTIES OUTPUT_NAME "InstancingDemo")

# Project identity (persistentDataPath + window icon + Windows VERSIONINFO).
if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoInstancingDemo DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoInstancingDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoInstancingDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoInstancingDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
