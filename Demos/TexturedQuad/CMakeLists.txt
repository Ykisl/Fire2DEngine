add_executable(DemoTexturedQuad src/Main.cpp)
target_link_libraries(DemoTexturedQuad PRIVATE Fire2D::Engine)
set_target_properties(DemoTexturedQuad PROPERTIES OUTPUT_NAME "TexturedQuad")

# Демо-шейдер встраивается в .exe через Fire2DShaderc --emit-cpp → kShader_TexturedQuad.
if(TARGET Fire2DShaderc)
    fire2d_add_shader(TARGET DemoTexturedQuad SHADER TexturedQuad.shader)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoTexturedQuad PROPERTIES SUFFIX ".html")
    target_link_options(DemoTexturedQuad PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoTexturedQuad PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
