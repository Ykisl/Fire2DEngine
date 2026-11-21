# Fire2DFontc - offline компилятор шрифтов: .font (type sdf | bitmap | sprite)
# → .fnt (header + глифы + кернинг + свой атлас либо путь атласа спрайтов).
#
# Источники: TTF/OTF (stb_truetype), листы глифов и BMFont (stb_image),
# атлас спрайтов (Fire2DAtlasBuild - та же сборка атласа, что у Fire2DAtlasc).
# Запускается из cmake/Fire2DFonts.cmake функцией fire2d_add_font().

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DFontc
    src/main.cpp
    src/FontAsset.cpp
    src/BakeTtf.cpp
    src/BakeSheet.cpp
    src/BakeBmfont.cpp
    src/BakeBitmap.cpp
    src/FontWriter.cpp
    src/stb_impl.cpp
)

target_include_directories(Fire2DFontc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/stb  # vendored stb_truetype/rect_pack
    ${PROJECT_SOURCE_DIR}/fire2dengine/include             # Fire2D/IO/Font/FontSerialization.h (только заголовки)
)
target_compile_features(Fire2DFontc PRIVATE cxx_std_20)
target_link_libraries(Fire2DFontc PRIVATE Fire2DAtlasBuild)

set_target_properties(Fire2DFontc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DFontc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
