# Fire2DAtlasc - offline компилятор .spriteatlas (текст) в .fsa + .ftex
# пару. Использует stb_image для decode source PNG/JPG и stb_rect_pack для
# bin packing'а в один атлас.
#
# Сборка атласа (разбор + нарезка + упаковка) - библиотека Fire2DAtlasBuild:
# её же линкует Fire2DFontc (Sprite-шрифт поверх атласа). Реализаций stb
# библиотека не содержит - их даёт каждый исполняемый файл (stb_impl.cpp).

cmake_minimum_required(VERSION 3.24)

add_library(Fire2DAtlasBuild STATIC
    src/AtlasBuild.cpp
)
target_include_directories(Fire2DAtlasBuild
    PUBLIC
        src
        ${PROJECT_SOURCE_DIR}/fire2dengine/include             # Fire2D/IO/Sprite/* + Texture/* (только заголовки; AtlasBuild.h отдаёт IO::SpriteAtlasData)
    PRIVATE
        ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/stb  # vendored stb headers
)
target_compile_features(Fire2DAtlasBuild PUBLIC cxx_std_20)

add_executable(Fire2DAtlasc
    src/main.cpp
    src/stb_impl.cpp
)
target_include_directories(Fire2DAtlasc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/stb
)
target_link_libraries(Fire2DAtlasc PRIVATE Fire2DAtlasBuild)

set_target_properties(Fire2DAtlasc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DAtlasBuild Fire2DAtlasc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
