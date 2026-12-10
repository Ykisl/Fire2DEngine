# Форматно-независимая сериализация и рефлексия. Не знает ни о Fire2DEngine,
# ни о конкретных backend'ах вроде IRIS.

set(_FIRE2D_SERIALIZATION_CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")
set(_FIRE2D_SERIALIZATION_CORE_TYPE STATIC)
if(FIRE2D_SHARED)
    set(_FIRE2D_SERIALIZATION_CORE_TYPE SHARED)
endif()

include(GenerateExportHeader)
add_library(Fire2DSerializationCore ${_FIRE2D_SERIALIZATION_CORE_TYPE}
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/src/IO/Serialization/TypeRegistry.cpp"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization.h"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization/Types.h"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization/Reader.h"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization/Writer.h"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization/TypeRegistry.h"
    "${_FIRE2D_SERIALIZATION_CORE_DIR}/include/Fire2D/IO/Serialization/Macros.h"
)
add_library(Fire2D::SerializationCore ALIAS Fire2DSerializationCore)

generate_export_header(Fire2DSerializationCore
    BASE_NAME FIRE2D_SERIALIZATION_CORE
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/include/Fire2D/IO/Serialization/CoreExport.h"
)
target_include_directories(Fire2DSerializationCore PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_SERIALIZATION_CORE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>)
target_compile_features(Fire2DSerializationCore PUBLIC cxx_std_20)
target_compile_options(Fire2DSerializationCore PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")

if(MSVC)
    target_compile_options(Fire2DSerializationCore PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DSerializationCore PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(Fire2DSerializationCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_SERIALIZATION_CORE_TYPE)
unset(_FIRE2D_SERIALIZATION_CORE_DIR)
