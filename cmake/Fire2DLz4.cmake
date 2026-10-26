# Fire2DLz4 - vendored lz4 static library (v1.10.0).
#
# Source лежит в fire2dengine/src/ThirdParty/lz4/ (см. LICENSE там же).
# Линкуется и в Fire2DEngine (для decompression), и в host-tools
# (Fire2DPackc, Fire2DManifestc - для compression при packing).
#
# Подключается из корневого CMakeLists.txt через include(Fire2DLz4.cmake).

set(_FIRE2D_LZ4_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine/src/ThirdParty/lz4")

add_library(Fire2DLz4 STATIC
    "${_FIRE2D_LZ4_SRC_DIR}/lz4.c"
    "${_FIRE2D_LZ4_SRC_DIR}/lz4hc.c"
)

target_include_directories(Fire2DLz4 PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_LZ4_SRC_DIR}>)

# C-код. Отключаем warnings для third-party (там много implicit-casts,
# которые нормальны для lz4 hot-loop).
if(MSVC)
    target_compile_options(Fire2DLz4 PRIVATE /w)
else()
    target_compile_options(Fire2DLz4 PRIVATE -w)
endif()

# Static-lib на Windows должна позиционировать-независимый код когда
# линкуется в SHARED Engine.
set_target_properties(Fire2DLz4 PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_LZ4_SRC_DIR)
