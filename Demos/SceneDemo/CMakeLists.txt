add_executable(DemoSceneDemo src/Main.cpp)
target_link_libraries(DemoSceneDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoSceneDemo PROPERTIES OUTPUT_NAME "SceneDemo")

if(EMSCRIPTEN)
    set_target_properties(DemoSceneDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoSceneDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoSceneDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
