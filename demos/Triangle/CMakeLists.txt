if(ANDROID)
    add_library(DemoTriangle SHARED src/Main.cpp)
else()
    add_executable(DemoTriangle src/Main.cpp)
endif()
target_link_libraries(DemoTriangle PRIVATE Fire2D::Engine)
set_target_properties(DemoTriangle PROPERTIES OUTPUT_NAME "Triangle")
if(ANDROID)
    fire2d_add_android_apk(TARGET DemoTriangle PACKAGE_NAME com.fire2d.triangle
                           LABEL "Fire2D Triangle")
endif()

# Демо-шейдер встраивается в .exe через Fire2DShaderc --emit-cpp → kShader_Triangle.
if(TARGET Fire2DShaderc)
    fire2d_add_shader(TARGET DemoTriangle SHADER Triangle.shader)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoTriangle PROPERTIES SUFFIX ".html")
    target_link_options(DemoTriangle PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoTriangle PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
