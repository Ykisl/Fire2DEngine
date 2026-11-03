add_executable(DemoAudioListenerDemo src/Main.cpp)
target_link_libraries(DemoAudioListenerDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoAudioListenerDemo PROPERTIES OUTPUT_NAME "AudioListenerDemo")

# Звуки: assets/Sfx/*.wav|.ogg -> .fsnd (Fire2DSoundc, опции из .meta) -> .fres.
# Runtime: Assets::LoadAudioClip("fres://Sfx/Hum").
fire2d_add_assets(TARGET DemoAudioListenerDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoAudioListenerDemo)

if(EMSCRIPTEN)
    set_target_properties(DemoAudioListenerDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoAudioListenerDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoAudioListenerDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
