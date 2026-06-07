# Fire2DShaderc — offline компилятор .shader файлов в .shader.bin
#
# Pipeline:
#   .shader → (parser)       → AST
#   HLSL    → (glslang)      → SPIR-V
#   SPIR-V  → (SPIRV-Cross)  → GLSL ES 3.00 / MSL / HLSL / ...
#   blobs   → (packager)     → .shader.bin
#
# Зависимости подтягиваются через FetchContent (~5 мин на первую сборку,
# дальше в кеше). После компиляции shaderc — самодостаточный .exe.

cmake_minimum_required(VERSION 3.24)

include(FetchContent)

# -----------------------------------------------------------------------------
# glslang — HLSL/GLSL → SPIR-V
# -----------------------------------------------------------------------------
set(SKIP_GLSLANG_INSTALL  ON  CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL           ON  CACHE BOOL "" FORCE) # нужен HLSL frontend
set(ENABLE_OPT            OFF CACHE BOOL "" FORCE) # SPIRV-Tools optimizer
set(GLSLANG_TESTS         OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL        OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING         OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    glslang
    GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
    GIT_TAG        15.0.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(glslang)

# -----------------------------------------------------------------------------
# SPIRV-Cross — SPIR-V → GLSL/MSL/HLSL
# -----------------------------------------------------------------------------
set(SPIRV_CROSS_CLI            OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS   OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SHARED         OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_STATIC         ON  CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_GLSL    ON  CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_HLSL    ON  CACHE BOOL "" FORCE) # D3D11 target
set(SPIRV_CROSS_ENABLE_MSL     ON  CACHE BOOL "" FORCE) # Metal target
set(SPIRV_CROSS_ENABLE_CPP     OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_C_API   OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_UTIL    OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SKIP_INSTALL   ON  CACHE BOOL "" FORCE)

FetchContent_Declare(
    spirv_cross
    GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
    GIT_TAG        vulkan-sdk-1.3.290.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(spirv_cross)

# -----------------------------------------------------------------------------
# Fire2DShaderc executable
# -----------------------------------------------------------------------------
add_executable(Fire2DShaderc
    src/main.cpp
    src/ShaderParser.cpp
    src/AstJsonDump.cpp
    src/HlslInjector.cpp
    src/SpirvCompiler.cpp
    src/SpirvTranspiler.cpp
    src/ShaderReflection.cpp
    src/BinaryPackager.cpp
    src/CppEmitter.cpp
    src/HlslPreprocessor.cpp
)

target_include_directories(Fire2DShaderc PRIVATE
    src
    ${CMAKE_SOURCE_DIR}/Fire2DEngine/include  # для Fire2D/Shading/ShaderBinary.h
)
target_compile_features(Fire2DShaderc PRIVATE cxx_std_23)

target_link_libraries(Fire2DShaderc PRIVATE
    glslang                          # GLSL/HLSL frontend
    glslang-default-resource-limits  # GetDefaultResources()
    SPIRV                            # SPIR-V backend
    spirv-cross-glsl                 # SPIR-V → GLSL ES 3.00
    spirv-cross-msl                  # SPIR-V → Metal Shading Language
    spirv-cross-hlsl                 # SPIR-V → HLSL (для D3D11+)
    spirv-cross-core
)

set_target_properties(Fire2DShaderc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DShaderc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
