# Fire2DTexc — offline компилятор PNG/JPG/TGA → .texture.
#
# stb_image.h декодирует source. На диск пишется TextureHeader + plain
# pixel blob (опционально mipchain). Runtime берёт байты прямой memcpy
# в RHI — никакого stb_image-decode на старте игры.

cmake_minimum_required(VERSION 3.24)
include(FetchContent)

# stb (stb_image.h) — Engine уже фетчит, но Tool строится отдельным
# проектом со своей копией.
FetchContent_Declare(
    stb_texc
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb_texc)

add_executable(Fire2DTexc
    src/main.cpp
)

target_include_directories(Fire2DTexc PRIVATE
    src
    ${stb_texc_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Fire2DEngine/include  # для Fire2D/IO/Texture/*
)
target_compile_features(Fire2DTexc PRIVATE cxx_std_20)

set_target_properties(Fire2DTexc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DTexc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
