# Fire2DTextureCodec - блочное сжатие текстур GPU (IO::Bc7 / IO::Bc6h /
# IO::BlockCompression): свои кодировщики и распаковщики BC7 и BC6H, без
# сторонних библиотек.
#
# Статическая библиотека: линкуют Fire2DEngine (PUBLIC - распаковка на CPU,
# когда устройство формат не поддерживает) и тулы сборки ассетов (Fire2DTexc:
# кодирование). Заголовки - fire2dengine/include/Fire2D/IO/Texture/Codec/ (без
# FIRE2D_EXPORT, как у Fire2DCompression).

set(_FIRE2D_TEXCODEC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")

set(_FIRE2D_TEXCODEC_SRC "${_FIRE2D_TEXCODEC_DIR}/src/IO/Texture/Codec")
add_library(Fire2DTextureCodec STATIC
    "${_FIRE2D_TEXCODEC_SRC}/BlockCompression.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Radiance.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc7/Bc7Decode.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc7/Bc7Encode.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc7/Bc7Fit.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc6h/Bc6hDecode.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc6h/Bc6hEncode.cpp"
    "${_FIRE2D_TEXCODEC_SRC}/Bc6h/Bc6hHalf.cpp"
)

target_include_directories(Fire2DTextureCodec PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_TEXCODEC_DIR}/include>)
target_compile_features(Fire2DTextureCodec PUBLIC cxx_std_20)
target_compile_options(Fire2DTextureCodec PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")

find_package(Threads REQUIRED)
target_link_libraries(Fire2DTextureCodec PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(Fire2DTextureCodec PRIVATE /W4 /permissive-)
else()
    # Кодирование BC7 - перебор режимов и разбиений: без оптимизации кук
    # текстур Debug-дерева шёл бы в десятки раз дольше. Кодек оптимизируется
    # всегда (под MSVC /O2 несовместим с /RTC1 Debug-конфигурации).
    target_compile_options(Fire2DTextureCodec PRIVATE -Wall -Wextra -Wpedantic -O2)
endif()

set_target_properties(Fire2DTextureCodec PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_TEXCODEC_SRC)
unset(_FIRE2D_TEXCODEC_DIR)
