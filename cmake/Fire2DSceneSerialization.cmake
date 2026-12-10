# Форматно-независимая сериализация сцен. Знает о Scene и SerializationCore,
# но не о IRIS; Fire2DEngine не линкует эту библиотеку.

set(_FIRE2D_SCENE_SERIALIZATION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")
set(_FIRE2D_SCENE_SERIALIZATION_TYPE STATIC)
if(FIRE2D_SHARED)
    set(_FIRE2D_SCENE_SERIALIZATION_TYPE SHARED)
endif()

include(GenerateExportHeader)
add_library(Fire2DSceneSerialization ${_FIRE2D_SCENE_SERIALIZATION_TYPE}
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/src/Scene/Serialization/SceneTypeRegistry.cpp"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/src/Scene/Serialization/SceneSerializer.cpp"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/src/Scene/Serialization/BuiltinSceneTypes.cpp"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/SceneTypeRegistry.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/SceneSerializer.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/ReferenceContext.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/WeakRefAdapter.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/BuiltinAdapters.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/AssetAdapters.h"
    "${_FIRE2D_SCENE_SERIALIZATION_DIR}/include/Fire2D/Scene/Serialization/Macros.h"
)
add_library(Fire2D::SceneSerialization ALIAS Fire2DSceneSerialization)

generate_export_header(Fire2DSceneSerialization
    BASE_NAME FIRE2D_SCENE_SERIALIZATION
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/include/Fire2D/Scene/Serialization/Export.h"
)
target_include_directories(Fire2DSceneSerialization PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>)
target_link_libraries(Fire2DSceneSerialization PUBLIC
    Fire2D::Engine
    Fire2D::SerializationCore
)
target_compile_features(Fire2DSceneSerialization PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(Fire2DSceneSerialization PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DSceneSerialization PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(Fire2DSceneSerialization PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_SCENE_SERIALIZATION_TYPE)
unset(_FIRE2D_SCENE_SERIALIZATION_DIR)
