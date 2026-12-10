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

# MSVC: исходники и строковые литералы - UTF-8 (/utf-8; иначе cl читает файлы в
# кодовой странице системы и портит не-ASCII строки - самоназвания языков и т.п.),
# без предупреждений о "небезопасных" getenv/sprintf CRT. Статический CRT - как
# -static у MinGW (.exe без VC++ Redistributable), но только когда Fire2D собирается
# сам: подключённый подпроектом (add_subdirectory) он берёт CRT игры, иначе
# смешанный /MT + /MD не слинкуется. /Zc:preprocessor и /utf-8 для кода игры
# ставят сами библиотеки движка (PUBLIC, см. Fire2DSerialization.cmake).
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>"
                        "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>")
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    if(PROJECT_IS_TOP_LEVEL AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endif()

option(FIRE2D_BUILD_TOOLS "Build host tools (Fire2DShaderc, ...)" ON)

# Сжатие движка (IO::Compression, свой LZ4): Engine + Fire2DPackc + программы без движка.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DCompression.cmake)
# Блочное сжатие текстур (BC7 / BC6H): распаковка в Engine, кодирование в Fire2DTexc.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DTextureCodec.cmake)
# Сериализация (IO::Serialization::Json): Engine + программы без движка.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSerialization.cmake)
# Форматно-независимая рефлексия и операции сериализации, без Engine и backend'ов.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSerializationCore.cmake)
# Бинарная сериализация (IO::Serialization::Iris): независимая от Engine библиотека.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DIris.cmake)
# Аудио-кодеки (QOA + stb_vorbis): .fsnd-декод в Engine и энкод в Fire2DSoundc.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSoundCodec.cmake)

set(FIRE2D_HOST_TOOLS_DIR "" CACHE PATH
    "Host build directory with Fire2D tools for a cross-compiled target")

if(ANDROID AND FIRE2D_BUILD_TOOLS)
    if(NOT FIRE2D_HOST_TOOLS_DIR)
        message(FATAL_ERROR
            "Android build needs host tools. Build the windows-mingw preset first "
            "and set FIRE2D_HOST_TOOLS_DIR to build/windows-mingw.")
    endif()
    foreach(_tool Fire2DShaderc Fire2DFontc Fire2DPackc Fire2DTexc
                  Fire2DManifestc Fire2DAtlasc Fire2DSpritec Fire2DIconc
                  Fire2DSettingsc Fire2DSoundc Fire2DMeshc)
        if(CMAKE_HOST_WIN32)
            set(_tool_path "${FIRE2D_HOST_TOOLS_DIR}/tools/${_tool}.exe")
        else()
            set(_tool_path "${FIRE2D_HOST_TOOLS_DIR}/tools/${_tool}")
        endif()
        if(NOT EXISTS "${_tool_path}")
            message(FATAL_ERROR "Fire2D host tool not found: ${_tool_path}")
        endif()
        add_executable(${_tool} IMPORTED GLOBAL)
        set_target_properties(${_tool} PROPERTIES IMPORTED_LOCATION "${_tool_path}")
    endforeach()
endif()

if(FIRE2D_BUILD_TOOLS AND NOT EMSCRIPTEN AND NOT ANDROID)
    add_subdirectory(tools/Fire2DShaderc)
    add_subdirectory(tools/Fire2DFontc)
    add_subdirectory(tools/Fire2DPackc)
    add_subdirectory(tools/Fire2DTexc)
    add_subdirectory(tools/Fire2DManifestc)
    add_subdirectory(tools/Fire2DAtlasc)
    add_subdirectory(tools/Fire2DSpritec)
    add_subdirectory(tools/Fire2DIconc)
    add_subdirectory(tools/Fire2DSettingsc)
    add_subdirectory(tools/Fire2DSoundc)
    add_subdirectory(tools/Fire2DMeshc)
endif()

# RC-язык (windres) нужен fire2d_add_icon для линковки иконки в .exe на Windows.
# Включаем на корневом уровне (а не lazy в функции - там scoping-проблемы).
# windres есть в MinGW UCRT64; на web/не-Windows RC не нужен.
if(WIN32 AND NOT EMSCRIPTEN)
    enable_language(RC)
endif()

# fire2d_target_platform() - целевая платформа ассетов (windows/linux/web/android).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DPlatform.cmake)
if(ANDROID)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DAndroid.cmake)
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
# fire2d_add_sound() / fire2d_add_sounds() - bake wav/ogg/flac/mp3 → .fsnd.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSounds.cmake)
# fire2d_add_mesh() / fire2d_add_meshes() - bake gltf/glb/fbx/obj → .fmesh.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DMeshes.cmake)
# fire2d_add_assets() - umbrella scanner + auto-cook dispatcher (.meta-aware).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DAssets.cmake)
# fire2d_add_icon() - иконка приложения (Fire2DIconc → .ico/.rc/.fico/favicon).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DIcon.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DProjectSettings.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DProject.cmake)
# fire2d_setup_target() - per-target output dir (bin/<name>/) + WIN32_EXECUTABLE.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DTarget.cmake)
# FIRE2D_RHI_BACKENDS + fire2d_add_render_runtime() - выбор GLES-провайдера
# (родной / ANGLE) и копирование его DLL рядом с exe.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DRenderBackends.cmake)

add_subdirectory(fire2dengine)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fire2DSceneSerialization.cmake)

if(FIRE2D_BUILD_SANDBOX)
    add_subdirectory(sandbox)
endif()

if(FIRE2D_BUILD_TESTS AND NOT EMSCRIPTEN AND NOT ANDROID)
    add_subdirectory(tests/IrisTests)
    add_subdirectory(tests/SceneSerializationTests)
    add_subdirectory(tests/PhysicsTests)
    add_subdirectory(tests/EngineTests)
    # GL render-regression. В отличие от headless EngineTests/PhysicsTests
    # создаёт реальный GLES3-контекст (скрытое окно) - ловит GL-state баги.
    # Требует дисплей/GPU в runtime; без него тест gracefully SKIP'ается.
    add_subdirectory(tests/RenderTests)
    # CMake macros tests — inline configure-time assertions. Не привязан к
    # EMSCRIPTEN guard поскольку тестит CMake-логику, не runtime.
    add_subdirectory(tests/CMakeTests)
endif()

if(FIRE2D_BUILD_DEMOS)
    add_subdirectory(demos/Triangle)
    if(ANDROID)
        add_subdirectory(demos/UiDemo)
    endif()
if(NOT ANDROID)
    add_subdirectory(demos/TexturedQuad)
    add_subdirectory(demos/Sprites)
    add_subdirectory(demos/DvdLogo)
    add_subdirectory(demos/CameraFlight)
    add_subdirectory(demos/SceneDemo)
    add_subdirectory(demos/AudioDemo)
    add_subdirectory(demos/AudioListenerDemo)
    add_subdirectory(demos/TilemapDemo)
    add_subdirectory(demos/ShaderDemo)
    add_subdirectory(demos/PostFxDemo)
    add_subdirectory(demos/WaterDemo)
    add_subdirectory(demos/SpriteMaterialDemo)
    add_subdirectory(demos/UiDemo)
    add_subdirectory(demos/PhysicsDemo)
    add_subdirectory(demos/ParticlesDemo)
    add_subdirectory(demos/ShapesDemo)
    add_subdirectory(demos/KinematicDemo)
    add_subdirectory(demos/SrgbDemo)
    add_subdirectory(demos/PremulDemo)
    add_subdirectory(demos/InstancingDemo)
    add_subdirectory(demos/ModelDemo)
    add_subdirectory(demos/RayTracingDemo)
    add_subdirectory(demos/RefractionDemo)
    add_subdirectory(demos/PerspectiveSpritesDemo)
    add_subdirectory(demos/RenderTextureDemo)
    add_subdirectory(demos/DepthDemo)
    add_subdirectory(demos/FontDemo)
    add_subdirectory(demos/InputDemo)
    add_subdirectory(demos/ActionsDemo)
    if(NOT EMSCRIPTEN)
        add_subdirectory(demos/SharedSerializationDemo)
    endif()
endif()
endif()
