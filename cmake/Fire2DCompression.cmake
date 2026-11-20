# Fire2DCompression - сжатие движка (IO::Compression): свой LZ4 - блоки и
# стандартные кадры .lz4, без сторонних библиотек.
#
# Статическая библиотека: линкуют Fire2DEngine (PUBLIC - игры зовут
# IO::Compression::Lz4 напрямую), Fire2DPackc и программы без движка
# (установщики, свои тулы игры). Заголовки - fire2dengine/include/Fire2D/IO/
# Compression/ (без FIRE2D_EXPORT: код всегда линкуется статически в того, кто
# его зовёт, и в DLL-сборке движка тоже).

set(_FIRE2D_COMPRESSION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")

add_library(Fire2DCompression STATIC
    "${_FIRE2D_COMPRESSION_DIR}/src/IO/Compression/Lz4Decode.cpp"
    "${_FIRE2D_COMPRESSION_DIR}/src/IO/Compression/Lz4Encode.cpp"
    "${_FIRE2D_COMPRESSION_DIR}/src/IO/Compression/Lz4Frame.cpp"
)

target_include_directories(Fire2DCompression PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_COMPRESSION_DIR}/include>)
target_compile_features(Fire2DCompression PUBLIC cxx_std_20)

# MSVC: заголовки - UTF-8 (PUBLIC - и для кода, который их включает).
target_compile_options(Fire2DCompression PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")

if(MSVC)
    target_compile_options(Fire2DCompression PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DCompression PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(Fire2DCompression PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_COMPRESSION_DIR)
