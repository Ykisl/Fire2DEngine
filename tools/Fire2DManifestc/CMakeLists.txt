# Fire2DManifestc - offline компилятор .manifest текста в .manifest.bin
# blob (F2DM формат). Парсер минималистичный (line-based), без vendored
# parser-зависимостей.

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DManifestc
    src/main.cpp
)

target_include_directories(Fire2DManifestc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/include  # для Fire2D/IO/Manifest/*
)
target_compile_features(Fire2DManifestc PRIVATE cxx_std_20)

set_target_properties(Fire2DManifestc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DManifestc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
