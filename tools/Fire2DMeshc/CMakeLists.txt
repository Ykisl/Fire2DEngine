# Host-side model compiler shared by the editor and CLI. The runtime reads .fmesh only.

cmake_minimum_required(VERSION 3.24)

add_library(Fire2DMeshCompiler STATIC
    src/MeshCompiler.cpp
    src/ImportGltf.cpp
    src/ImportUfbx.cpp
    src/MeshWriter.cpp
    src/SkinWriter.cpp
    src/UfbxSkin.cpp
    src/UfbxAnimation.cpp
    src/WeightTransfer.cpp
    src/ImportOptions.cpp
    src/cgltf_impl.c
    external/ufbx/ufbx.c
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/IO/Mesh/MeshTangents.cpp   # тангенты MikkTSpace - общие с движком
)

target_include_directories(Fire2DMeshCompiler PRIVATE
    src
    external/cgltf
    external/ufbx
    ${PROJECT_SOURCE_DIR}/fire2dengine/include     # Fire2D/IO/Mesh/*
)
target_compile_features(Fire2DMeshCompiler PRIVATE cxx_std_20)

# Вендоренный C-код - без предупреждений движка.
set_source_files_properties(external/ufbx/ufbx.c src/cgltf_impl.c
    PROPERTIES COMPILE_OPTIONS "-w")

target_include_directories(Fire2DMeshCompiler PUBLIC include)
add_executable(Fire2DMeshc src/main.cpp)
target_include_directories(Fire2DMeshc PRIVATE ${PROJECT_SOURCE_DIR}/fire2dengine/include)
target_compile_features(Fire2DMeshc PRIVATE cxx_std_20)
target_link_libraries(Fire2DMeshc PRIVATE Fire2DMeshCompiler)
set_target_properties(Fire2DMeshc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DMeshc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
