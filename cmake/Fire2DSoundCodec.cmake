# Fire2DSoundCodec - vendored аудио-кодеки (static library).
#
#   qoa.h        (Dominic Szablewski, MIT)      - Quite OK Audio: энкодер + декодер
#   stb_vorbis.c (Sean Barrett, public domain)  - Ogg Vorbis декодер
#
# Source лежит в fire2dengine/src/ThirdParty/{qoa,stb_vorbis}/. Линкуется и в
# Fire2DEngine (декод .fsnd + Vorbis-бэкенд miniaudio + SF3 у TinySoundFont), и
# в host-tool Fire2DSoundc (энкод QOA, разбор Ogg при запекании .fsnd).
# Реализации живут ТОЛЬКО здесь: engine/tool подключают stb_vorbis.c с
# STB_VORBIS_HEADER_ONLY, а qoa.h - без QOA_IMPLEMENTATION.
#
# Подключается из корневого CMakeLists.txt через include(Fire2DSoundCodec.cmake).

set(_FIRE2D_TP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine/src/ThirdParty")

add_library(Fire2DSoundCodec STATIC
    "${_FIRE2D_TP_DIR}/qoa/qoa_impl.c"
    "${_FIRE2D_TP_DIR}/stb_vorbis/stb_vorbis.c"
)

target_include_directories(Fire2DSoundCodec PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_TP_DIR}/qoa>
    $<BUILD_INTERFACE:${_FIRE2D_TP_DIR}/stb_vorbis>)

# C-код third-party - warnings отключены (как у Fire2DLz4).
if(MSVC)
    target_compile_options(Fire2DSoundCodec PRIVATE /w)
else()
    target_compile_options(Fire2DSoundCodec PRIVATE -w)
endif()

set_target_properties(Fire2DSoundCodec PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_TP_DIR)
