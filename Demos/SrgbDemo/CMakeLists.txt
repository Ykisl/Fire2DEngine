add_executable(DemoSrgbDemo src/Main.cpp)
target_link_libraries(DemoSrgbDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoSrgbDemo PROPERTIES OUTPUT_NAME "SrgbDemo")

# Запекаем assets/gradient.png → Library/gradient.ftex С ФЛАГОМ SRGB - это и
# есть проверяемая нога: FromTextureBlob при linear ON прочитает флаг и
# зальёт текстуру как RGBA8_SRGB (GPU линеаризует на сэмпле).
fire2d_add_textures(TARGET     DemoSrgbDemo
                    SOURCE_DIR assets
                    SRGB)

# Pack cooked Library/ → SrgbDemo.fres (STRIP_EXT убирает .ftex → entry "gradient").
fire2d_add_pack(TARGET DemoSrgbDemo)

if(EMSCRIPTEN)
    set_target_properties(DemoSrgbDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoSrgbDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoSrgbDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
