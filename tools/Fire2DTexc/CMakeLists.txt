# Fire2DTexc - offline компилятор PNG/JPG/TGA/HDR → .ftex.
#
# stb_image.h декодирует source. На диск пишется TextureHeader + pixel blob
# (опционально mipchain): RGBA8 / R8 как есть либо блоки BC7 / BC6H
# (Fire2DTextureCodec). Runtime берёт байты прямой memcpy в RHI - никакого
# stb_image-decode на старте игры.

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DTexc
    src/main.cpp
    src/Mips.h
)

target_include_directories(Fire2DTexc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/stb  # vendored stb_image
    ${PROJECT_SOURCE_DIR}/fire2dengine/include             # для Fire2D/IO/Texture/*
)
target_compile_features(Fire2DTexc PRIVATE cxx_std_20)
target_link_libraries(Fire2DTexc PRIVATE Fire2DTextureCodec)

set_target_properties(Fire2DTexc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DTexc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
