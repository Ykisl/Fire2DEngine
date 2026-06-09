add_executable(DemoShapesDemo src/Main.cpp)
target_link_libraries(DemoShapesDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoShapesDemo PROPERTIES OUTPUT_NAME "ShapesDemo")

if(EMSCRIPTEN)
    set_target_properties(DemoShapesDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoShapesDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoShapesDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
