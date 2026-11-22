# Fire2DMeshc - offline компилятор 3D-моделей: glTF/GLB, FBX, OBJ → .fmesh.
#
# cgltf читает glTF, ufbx - FBX (binary/ASCII) и OBJ (+.mtl). Обе библиотеки
# живут только в туле: рантайм движка читает готовый .fmesh (Fire2D/IO/Mesh).

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DMeshc
    src/main.cpp
    src/ImportGltf.cpp
    src/ImportUfbx.cpp
    src/MeshWriter.cpp
    src/SkinWriter.cpp
    src/UfbxSkin.cpp
    src/WeightTransfer.cpp
    src/ImportOptions.cpp
    src/cgltf_impl.c
    external/ufbx/ufbx.c
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/IO/Mesh/MeshTangents.cpp   # тангенты MikkTSpace - общие с движком
)

target_include_directories(Fire2DMeshc PRIVATE
    src
    external/cgltf
    external/ufbx
    ${PROJECT_SOURCE_DIR}/fire2dengine/include     # Fire2D/IO/Mesh/*
)
target_compile_features(Fire2DMeshc PRIVATE cxx_std_20)

# Вендоренный C-код - без предупреждений движка.
set_source_files_properties(external/ufbx/ufbx.c src/cgltf_impl.c
    PROPERTIES COMPILE_OPTIONS "-w")

set_target_properties(Fire2DMeshc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DMeshc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
