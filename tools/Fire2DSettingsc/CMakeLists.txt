# Fire2DSettingsc - offline кукер ProjectSettings: .projectsettings (текст,
# per-platform блоки) → F2PS-блоб → C++ байт-массив (embed как kShader_*/
# kIcon_Default), регистрируется через ProjectSettings::SetBakedBlob (--register).

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DSettingsc
    src/main.cpp
)

target_include_directories(Fire2DSettingsc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/include   # Fire2D/IO/ProjectSettings/*
)
target_compile_features(Fire2DSettingsc PRIVATE cxx_std_20)

set_target_properties(Fire2DSettingsc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DSettingsc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
