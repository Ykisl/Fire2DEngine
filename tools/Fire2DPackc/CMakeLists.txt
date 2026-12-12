# Fire2DPackc - offline компилятор assets/ → .fres (+ inline или external .fpck).
#
# Сканит указанную папку рекурсивно, пакует каждый файл в .fpck с LZ4-
# компрессией (или Raw для уже-сжатых форматов), затем строит .fres с
# глобальным path-index. LZ4 - свой код движка, уровень Max
# (Fire2DCompression, см. cmake/Fire2DCompression.cmake).

cmake_minimum_required(VERSION 3.24)

add_library(Fire2DPackCompiler STATIC src/PackCompiler.cpp)
target_include_directories(Fire2DPackCompiler PUBLIC include ${PROJECT_SOURCE_DIR}/fire2dengine/include)
target_compile_features(Fire2DPackCompiler PUBLIC cxx_std_20)
target_link_libraries(Fire2DPackCompiler PRIVATE Fire2DCompression)

add_executable(Fire2DPackc
    src/main.cpp
)

target_include_directories(Fire2DPackc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/include  # для Fire2D/IO/Fpck|Fres|Crc32
)
target_compile_features(Fire2DPackc PRIVATE cxx_std_20)

target_link_libraries(Fire2DPackc PRIVATE Fire2DPackCompiler)

set_target_properties(Fire2DPackc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DPackc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
