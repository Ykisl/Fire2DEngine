# Fire2DShaderc - offline компилятор .shader файлов в .fgs
#
# Pipeline:
#   .shader → (parser)       → AST
#   HLSL    → (glslang)      → SPIR-V
#   SPIR-V  → (SPIRV-Cross)  → GLSL ES 3.00 / MSL / HLSL / ...
#   blobs   → (packager)     → .fgs
#
# Зависимости vendor'ятся локально в external/ (см. external/glslang/LICENSE.txt
# и external/SPIRV-Cross/LICENSE) - никаких сетевых скачиваний при первом
# configure. Build полностью offline.

cmake_minimum_required(VERSION 3.24)

# -----------------------------------------------------------------------------
# glslang - HLSL/GLSL → SPIR-V (vendored 15.0.0 в external/glslang/)
# -----------------------------------------------------------------------------
set(SKIP_GLSLANG_INSTALL    ON  CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL             ON  CACHE BOOL "" FORCE) # нужен HLSL frontend
set(ENABLE_OPT              OFF CACHE BOOL "" FORCE) # SPIRV-Tools optimizer
set(GLSLANG_TESTS           OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL          OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING           OFF CACHE BOOL "" FORCE)

add_subdirectory(external/glslang EXCLUDE_FROM_ALL)

# -----------------------------------------------------------------------------
# SPIRV-Cross - SPIR-V → GLSL/MSL/HLSL
# (vendored vulkan-sdk-1.3.290.0 в external/SPIRV-Cross/)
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

add_subdirectory(external/SPIRV-Cross EXCLUDE_FROM_ALL)

# -----------------------------------------------------------------------------
# Shared host compiler and command-line frontend
# -----------------------------------------------------------------------------
add_library(Fire2DShaderCompiler STATIC
    src/DxcLoader.cpp
    src/DxilReflection.cpp
    src/DxilRuntimeData.cpp
    src/RayTracingCompiler.cpp
    src/RayTracingInjector.cpp
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/IO/Shader/RayTracingShaderSerialization.cpp   # .frt - общий с движком
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/IO/Shader/ShaderSerialization.cpp             # .fgs - общий с движком
    src/ShaderCompiler.cpp
    src/ShaderParser.cpp
    src/HlslInjector.cpp
    src/LitInjector.cpp
    src/SpirvCompiler.cpp
    src/SpirvTranspiler.cpp
    src/ShaderReflection.cpp
    src/BinaryPackager.cpp
    src/HlslPreprocessor.cpp
    src/DxilCompiler.cpp
)

target_include_directories(Fire2DShaderCompiler PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/include  # Fire2D/IO/Shader/* (данные и формат .fgs / .frt)
    ${PROJECT_BINARY_DIR}/fire2dengine/include  # сгенерированный Fire2DExport.h
)
# Чтение/запись .fgs и .frt собираются внутрь тула - FIRE2D_EXPORT пустой.
target_compile_definitions(Fire2DShaderCompiler PRIVATE FIRE2D_STATIC_DEFINE)
target_compile_features(Fire2DShaderCompiler PRIVATE cxx_std_23)

target_link_libraries(Fire2DShaderCompiler PRIVATE
    glslang                          # GLSL/HLSL frontend
    glslang-default-resource-limits  # GetDefaultResources()
    SPIRV                            # SPIR-V backend
    spirv-cross-glsl                 # SPIR-V → GLSL ES 3.00
    spirv-cross-msl                  # SPIR-V → Metal Shading Language
    spirv-cross-hlsl                 # SPIR-V → HLSL (для D3D11+)
    spirv-cross-core
)

target_include_directories(Fire2DShaderCompiler PUBLIC include)
add_executable(Fire2DShaderc src/main.cpp src/AstJsonDump.cpp src/CppEmitter.cpp)
target_include_directories(Fire2DShaderc PRIVATE
    ${PROJECT_SOURCE_DIR}/fire2dengine/include
    ${PROJECT_BINARY_DIR}/fire2dengine/include)
target_compile_definitions(Fire2DShaderc PRIVATE FIRE2D_STATIC_DEFINE)
target_compile_features(Fire2DShaderc PRIVATE cxx_std_23)
set_target_properties(Fire2DShaderc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

# Both the CLI and editor resolve the DXIL compiler relative to their own executable.
target_include_directories(Fire2DShaderCompiler PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/dxc/inc")
function(fire2d_add_shader_compiler target)
    target_link_libraries(${target} PRIVATE Fire2DShaderCompiler)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/external/dxc/bin/x64/dxcompiler.dll"
                    "$<TARGET_FILE_DIR:${target}>/dxcompiler.dll"
            VERBATIM)
    endif()
endfunction()
fire2d_add_shader_compiler(Fire2DShaderc)

if(EMSCRIPTEN)
    set_target_properties(Fire2DShaderc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
