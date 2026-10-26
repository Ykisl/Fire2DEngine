add_executable(Sandbox src/Main.cpp)
target_link_libraries(Sandbox PRIVATE Fire2D::Engine)

if(EMSCRIPTEN)
    set_target_properties(Sandbox PROPERTIES SUFFIX ".html")
    target_link_options(Sandbox PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    # Debug - консоль (для логов), Release/MinSizeRel/RelWithDebInfo - без консоли (GUI-subsystem).
    set_target_properties(Sandbox PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
