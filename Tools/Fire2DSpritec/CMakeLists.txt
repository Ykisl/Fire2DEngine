# Fire2DSpritec — offline компилятор `.sprite` (declarative source) →
# `.texture` (baked pixel blob) + `.fspr` (sprite metadata: name, pivot,
# texture URI). Логика bake'а текстуры дублирует Fire2DTexc — оба тула
# self-contained.

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DSpritec
    src/main.cpp
)

target_include_directories(Fire2DSpritec PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/src/ThirdParty/stb  # vendored stb_image
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/include             # для Fire2D/IO/Sprite/* и Texture/*
)
target_compile_features(Fire2DSpritec PRIVATE cxx_std_20)

set_target_properties(Fire2DSpritec PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DSpritec PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
