# Fire2DAtlasc — offline компилятор .spriteatlas (текст) в .fsa + .texture
# пару. Использует stb_image для decode source PNG/JPG и stb_rect_pack для
# bin packing'а в один атлас.

cmake_minimum_required(VERSION 3.24)
include(FetchContent)

# stb (stb_image.h + stb_rect_pack.h) — отдельная копия для tool'a.
FetchContent_Declare(
    stb_atlasc
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb_atlasc)

add_executable(Fire2DAtlasc
    src/main.cpp
)

target_include_directories(Fire2DAtlasc PRIVATE
    src
    ${stb_atlasc_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/Fire2DEngine/include  # для Fire2D/IO/SpriteAtlas/* + Texture/*
)
target_compile_features(Fire2DAtlasc PRIVATE cxx_std_20)

set_target_properties(Fire2DAtlasc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DAtlasc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
