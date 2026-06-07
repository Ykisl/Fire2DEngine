# Fire2DFontc — offline компилятор .ttf/.otf шрифтов в .fnt атласы.
#
# Pipeline:
#   .ttf → (stb_truetype) → packed glyph bitmaps + metrics
#                          → .fnt (header + glyph table + R8 atlas)
#
# Запускается из cmake/Fire2DFonts.cmake функцией fire2d_add_font() —
# результат либо встраивается в exe (MODE EMBED), либо кладётся рядом с
# бинарём (MODE EXTERNAL), точно как делает Fire2DShaderc для шейдеров.

cmake_minimum_required(VERSION 3.24)
include(FetchContent)

# stb (stb_truetype.h) — для рантайма движка уже фетчим, но Tool строится
# отдельным проектом, поэтому делаем независимую копию.
FetchContent_Declare(
    stb_fontc
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb_fontc)

add_executable(Fire2DFontc
    src/main.cpp
)

target_include_directories(Fire2DFontc PRIVATE
    src
    ${stb_fontc_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Fire2DEngine/include  # для Fire2D/Graphics/FontBinary.h
)
target_compile_features(Fire2DFontc PRIVATE cxx_std_20)

set_target_properties(Fire2DFontc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DFontc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
