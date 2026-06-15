add_executable(DemoSprites src/Main.cpp)
target_link_libraries(DemoSprites PRIVATE Fire2D::Engine)
set_target_properties(DemoSprites PROPERTIES OUTPUT_NAME "Sprites")

# Единая идентичность проекта из project_settings/: runtime-блоб (company/
# product/version → persistentDataPath) + иконка (поле icon) + метаданные .exe
# (Windows VERSIONINFO из company/product/version/copyright/description).
if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoSprites DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoSprites PROPERTIES SUFFIX ".html")
    target_link_options(DemoSprites PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoSprites PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
