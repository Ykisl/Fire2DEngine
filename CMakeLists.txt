cmake_minimum_required(VERSION 3.24)
project(Fire2D LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Экспорт compile_commands.json - чтобы IDE (VS Code / clangd) видели
# правильные флаги (в т.ч. -std=c++20) и не ругались на std::span.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif()

option(FIRE2D_SHARED  "Build Fire2DEngine as a shared library (native only)" OFF)
option(FIRE2D_BUILD_SANDBOX "Build the Sandbox test application" ON)
option(FIRE2D_BUILD_DEMOS   "Build demo applications"             ON)
option(FIRE2D_BUILD_TESTS   "Build engine test executables"       ON)

if(EMSCRIPTEN)
    set(FIRE2D_PLATFORM_WEB ON)
    set(FIRE2D_SHARED OFF CACHE BOOL "" FORCE)
else()
    set(FIRE2D_PLATFORM_NATIVE ON)
endif()

# MinGW: статически линкуем GCC/libstdc++/winpthread рантаймы, чтобы .exe
# не зависел от DLL из MSYS2/Git-for-Windows и запускался на любой машине.
if(MINGW AND NOT EMSCRIPTEN)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

option(FIRE2D_BUILD_TOOLS "Build host tools (Fire2DShaderc, ...)" ON)

# Vendored static deps used by Engine и host-tools (lz4 для .fpck compression).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DLz4.cmake)

if(FIRE2D_BUILD_TOOLS AND NOT EMSCRIPTEN)
    add_subdirectory(Tools/Fire2DShaderc)
    add_subdirectory(Tools/Fire2DFontc)
    add_subdirectory(Tools/Fire2DPackc)
    add_subdirectory(Tools/Fire2DTexc)
    add_subdirectory(Tools/Fire2DManifestc)
    add_subdirectory(Tools/Fire2DAtlasc)
    add_subdirectory(Tools/Fire2DSpritec)
    add_subdirectory(Tools/Fire2DIconc)
    add_subdirectory(Tools/Fire2DSettingsc)
endif()

# RC-язык (windres) нужен fire2d_add_icon для линковки иконки в .exe на Windows.
# Включаем на корневом уровне (а не lazy в функции - там scoping-проблемы).
# windres есть в MinGW UCRT64; на web/не-Windows RC не нужен.
if(WIN32 AND NOT EMSCRIPTEN)
    enable_language(RC)
endif()

# fire2d_add_shader() - для билда .shader → встроенный C++ массив байт.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DShaders.cmake)
# fire2d_add_font() - для билда .ttf → .fnt атлас (offline pre-bake).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DFonts.cmake)
# fire2d_add_pack() - для билда assets/ → .fres bundle.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DPack.cmake)
# fire2d_add_textures() - bulk PNG/JPG → .ftex pre-bake.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DTextures.cmake)
# fire2d_add_manifest() - text .manifest → binary .fam (Fire Asset Manifest).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DManifest.cmake)
# fire2d_add_spriteatlases() - bake .spriteatlas → .fsa + _atlas.ftex.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSpriteAtlases.cmake)
# fire2d_add_sprite() / fire2d_add_sprites() - bake .sprite → .ftex + .fspr.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSprites.cmake)
# fire2d_add_assets() - umbrella scanner + auto-cook dispatcher (.meta-aware).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DAssets.cmake)
# fire2d_add_icon() - иконка приложения (Fire2DIconc → .ico/.rc/.fico/favicon).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DIcon.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DProjectSettings.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DProject.cmake)
# fire2d_setup_target() - per-target output dir (bin/<name>/) + WIN32_EXECUTABLE.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DTarget.cmake)

add_subdirectory(Fire2DEngine)

if(FIRE2D_BUILD_SANDBOX)
    add_subdirectory(Sandbox)
endif()

if(FIRE2D_BUILD_TESTS AND NOT EMSCRIPTEN)
    add_subdirectory(Tests/PhysicsTests)
    add_subdirectory(Tests/EngineTests)
    # GL render-regression. В отличие от headless EngineTests/PhysicsTests
    # создаёт реальный GLES3-контекст (скрытое окно) - ловит GL-state баги.
    # Требует дисплей/GPU в runtime; без него тест gracefully SKIP'ается.
    add_subdirectory(Tests/RenderTests)
    # CMake macros tests — inline configure-time assertions. Не привязан к
    # EMSCRIPTEN guard поскольку тестит CMake-логику, не runtime.
    add_subdirectory(Tests/CMakeTests)
endif()

if(FIRE2D_BUILD_DEMOS)
    add_subdirectory(Demos/Triangle)
    add_subdirectory(Demos/TexturedQuad)
    add_subdirectory(Demos/Sprites)
    add_subdirectory(Demos/DvdLogo)
    add_subdirectory(Demos/CameraFlight)
    add_subdirectory(Demos/SceneDemo)
    add_subdirectory(Demos/AudioDemo)
    add_subdirectory(Demos/AudioListenerDemo)
    add_subdirectory(Demos/TilemapDemo)
    add_subdirectory(Demos/ShaderDemo)
    add_subdirectory(Demos/PostFxDemo)
    add_subdirectory(Demos/WaterDemo)
    add_subdirectory(Demos/SpriteMaterialDemo)
    add_subdirectory(Demos/UiDemo)
    add_subdirectory(Demos/PhysicsDemo)
    add_subdirectory(Demos/ParticlesDemo)
    add_subdirectory(Demos/ShapesDemo)
    add_subdirectory(Demos/KinematicDemo)
    add_subdirectory(Demos/SrgbDemo)
    add_subdirectory(Demos/PremulDemo)
    add_subdirectory(Demos/InstancingDemo)
    add_subdirectory(Demos/RefractionDemo)
    add_subdirectory(Demos/PerspectiveSpritesDemo)
    add_subdirectory(Demos/RenderTextureDemo)
    add_subdirectory(Demos/DepthDemo)
endif()
