add_executable(DemoPerspectiveSpritesDemo src/Main.cpp)
target_link_libraries(DemoPerspectiveSpritesDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoPerspectiveSpritesDemo PROPERTIES OUTPUT_NAME "PerspectiveSpritesDemo")

if(EMSCRIPTEN)
    set_target_properties(DemoPerspectiveSpritesDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoPerspectiveSpritesDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoPerspectiveSpritesDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
