# Fire2DIris - бинарная сериализация IO::Serialization::Iris. Независима от
# Fire2DEngine, Scene и игровых типов; подходит движку, редактору и отдельным тулам.

set(_FIRE2D_IRIS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")

add_library(Fire2DIris STATIC
    "${_FIRE2D_IRIS_DIR}/src/IO/Serialization/Iris/Reader.cpp"
    "${_FIRE2D_IRIS_DIR}/src/IO/Serialization/Iris/Writer.cpp"
    "${_FIRE2D_IRIS_DIR}/include/Fire2D/IO/Serialization/Iris.h"
    "${_FIRE2D_IRIS_DIR}/include/Fire2D/IO/Serialization/Iris/Types.h"
    "${_FIRE2D_IRIS_DIR}/include/Fire2D/IO/Serialization/Iris/Reader.h"
    "${_FIRE2D_IRIS_DIR}/include/Fire2D/IO/Serialization/Iris/Writer.h"
)
add_library(Fire2D::Iris ALIAS Fire2DIris)
target_link_libraries(Fire2DIris PUBLIC Fire2D::SerializationCore)

target_include_directories(Fire2DIris PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_IRIS_DIR}/include>)
target_compile_features(Fire2DIris PUBLIC cxx_std_20)
target_compile_options(Fire2DIris PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")

if(MSVC)
    target_compile_options(Fire2DIris PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DIris PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(Fire2DIris PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_IRIS_DIR)
