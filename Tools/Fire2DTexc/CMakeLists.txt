# Fire2DTexc — offline компилятор PNG/JPG/TGA → .texture.
#
# stb_image.h декодирует source. На диск пишется TextureHeader + plain
# pixel blob (опционально mipchain). Runtime берёт байты прямой memcpy
# в RHI — никакого stb_image-decode на старте игры.

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DTexc
    src/main.cpp
)

target_include_directories(Fire2DTexc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/src/ThirdParty/stb  # vendored stb_image
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/include             # для Fire2D/IO/Texture/*
)
target_compile_features(Fire2DTexc PRIVATE cxx_std_20)

set_target_properties(Fire2DTexc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DTexc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
