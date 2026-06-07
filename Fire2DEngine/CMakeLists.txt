include(FetchContent)
include(GenerateExportHeader)

set(FIRE2D_SOURCES
    src/Core/Application.cpp
    src/Core/AssetManager.cpp
    src/Core/Log.cpp
    src/Graphics/EngineConstants.cpp
    src/Graphics/Text/Font.cpp
    src/Graphics/GraphicsContext.cpp
    src/Graphics/Material.cpp
    src/Graphics/Mesh.cpp
    src/Graphics/Primitives.cpp
    src/Graphics/Shader.cpp
    src/Graphics/SpriteBatch.cpp
    src/Graphics/LineBatch.cpp
    src/Graphics/Texture.cpp
    src/Graphics/RenderTexture.cpp
    src/Debug/Debug.cpp
    src/Input/Input.cpp
    src/Platform/Window.cpp
    src/ThirdParty/stb_image.cpp
    src/ThirdParty/miniaudio_impl.cpp
    src/ThirdParty/tsf_impl.cpp
    src/Audio/AudioEngine.cpp
    src/Audio/AudioClip.cpp
    src/Audio/SoundFont.cpp
    src/Audio/MidiTrack.cpp
    src/Tilemap/Tileset.cpp
    src/Tilemap/Tilemap.cpp
    src/Scene/Scene.cpp
    src/Shading/ShaderAsset.cpp
    src/UI/RectTransform.cpp
    src/UI/Canvas.cpp
    src/UI/Image.cpp
    src/UI/SDFTextBatch.cpp
    src/UI/EventSystem.cpp
    src/UI/Selectable.cpp
    src/UI/Slider.cpp
    src/UI/Scrollbar.cpp
    src/UI/Layout/LayoutGroup.cpp
    src/UI/Layout/ContentSizeFitter.cpp
    src/UI/Layout/HorizontalLayoutGroup.cpp
    src/UI/Layout/VerticalLayoutGroup.cpp
    src/UI/Layout/GridLayoutGroup.cpp
    src/UI/Text/Text.cpp
    src/UI/Text/RichText.cpp
    src/Physics/PhysicsWorld.cpp
    src/Physics/Narrowphase.cpp
    src/Physics/Queries.cpp
    src/Physics/UniformGrid.cpp
    src/IO/FileSystem.cpp
    src/IO/FresMount.cpp
    src/IO/FpckReader.cpp
    src/IO/ManifestLoader.cpp
    src/IO/AsyncManifestLoader.cpp
    src/IO/ThreadPool.cpp
    src/Graphics/SpriteAtlas.cpp
    src/Graphics/SpriteAnimation.cpp
    src/Scene/SpriteAnimator.cpp
    src/Animation/Easing.cpp
    src/Animation/TweenHandle.cpp
    src/Animation/TweenManager.cpp
    src/Animation/Tween.cpp
    src/Animation/SequenceHandle.cpp
    src/RHI/OpenGL/GLES3Device.cpp
    src/RHI/OpenGL/GLES3Shader.cpp
    src/RHI/OpenGL/GLES3Buffer.cpp
    src/RHI/OpenGL/GLES3Pipeline.cpp
    src/RHI/OpenGL/GLES3Texture.cpp
    src/RHI/OpenGL/GLES3RenderTarget.cpp
)

set(FIRE2D_HEADERS
    include/Fire2D/Fire2D.h
    include/Fire2D/Core/Application.h
    include/Fire2D/Core/AssetManager.h
    include/Fire2D/Core/Log.h
    include/Fire2D/Graphics/Camera2D.h
    include/Fire2D/Graphics/Text/Font.h
    include/Fire2D/Graphics/Text/FontGlyph.h
    include/Fire2D/Graphics/Text/FontBinary.h
    include/Fire2D/Graphics/Text/FontBinaryHeader.h
    include/Fire2D/Graphics/Text/FontBinaryGlyph.h
    include/Fire2D/Graphics/Text/FontBinaryFlags.h
    include/Fire2D/Graphics/GraphicsContext.h
    include/Fire2D/Graphics/Material.h
    include/Fire2D/Graphics/Mesh.h
    include/Fire2D/Graphics/Primitives.h
    include/Fire2D/Graphics/Shader.h
    include/Fire2D/Graphics/Sprite.h
    include/Fire2D/Graphics/SpriteBatch.h
    include/Fire2D/Graphics/LineBatch.h
    include/Fire2D/Graphics/Texture.h
    include/Fire2D/Graphics/RenderTexture.h
    include/Fire2D/Debug/Debug.h
    include/Fire2D/Graphics/Vertex2D.h
    include/Fire2D/Graphics/VertexLayout.h
    include/Fire2D/Input/Gamepad.h
    include/Fire2D/Input/Input.h
    include/Fire2D/Input/Keys.h
    include/Fire2D/Math/Math.h
    include/Fire2D/Math/Mathf.h
    include/Fire2D/Math/Vec2.h
    include/Fire2D/Math/Vec3.h
    include/Fire2D/Math/Vec4.h
    include/Fire2D/Math/Mat3.h
    include/Fire2D/Math/Mat4.h
    include/Fire2D/Math/Quat.h
    include/Fire2D/Math/Transform2D.h
    include/Fire2D/Math/Rect.h
    include/Fire2D/Math/ITransform.h
    include/Fire2D/Platform/Window.h
    include/Fire2D/UI/Button.h
    include/Fire2D/UI/Canvas.h
    include/Fire2D/UI/EventSystem.h
    include/Fire2D/UI/Graphic.h
    include/Fire2D/UI/Image.h
    include/Fire2D/UI/PointerHandler.h
    include/Fire2D/UI/RectTransform.h
    include/Fire2D/UI/SDFTextBatch.h
    include/Fire2D/UI/Selectable.h
    include/Fire2D/UI/Slider.h
    include/Fire2D/UI/Scrollbar.h
    include/Fire2D/UI/Text.h
    include/Fire2D/UI/Toggle.h
    include/Fire2D/UI/Text/RichText.h
    include/Fire2D/UI/Text/Utf8.h
    include/Fire2D/UI/VertexSDFText.h
    include/Fire2D/UI/Layout/LayoutPadding.h
    include/Fire2D/UI/Layout/LayoutGroup.h
    include/Fire2D/UI/Layout/HorizontalLayoutGroup.h
    include/Fire2D/UI/Layout/VerticalLayoutGroup.h
    include/Fire2D/UI/Layout/GridLayoutGroup.h
    include/Fire2D/UI/Layout/ContentSizeFitter.h
    include/Fire2D/UI/Layout/ILayoutElement.h
    include/Fire2D/Scene/Component.h
    include/Fire2D/Scene/SpriteRenderer.h
    include/Fire2D/Scene/LineRenderer.h
    include/Fire2D/Scene/Camera.h
    include/Fire2D/Scene/GameObject.h
    include/Fire2D/Scene/Scene.h
    include/Fire2D/Scene/SceneApp.h
    include/Fire2D/Physics/Collider.h
    include/Fire2D/Physics/CircleCollider.h
    include/Fire2D/Physics/BoxCollider.h
    include/Fire2D/Physics/PhysicsWorld.h
    include/Fire2D/Physics/UniformGrid.h
    include/Fire2D/Physics/Contact.h
    include/Fire2D/Physics/Rigidbody2D.h
    include/Fire2D/IO/Crc32.h
    include/Fire2D/IO/FileSystem.h
    include/Fire2D/IO/FpckReader.h
    include/Fire2D/IO/FresMount.h
    include/Fire2D/IO/IMount.h
    include/Fire2D/IO/ManifestLoader.h
    include/Fire2D/IO/AsyncManifestLoader.h
    include/Fire2D/IO/ThreadPool.h
    include/Fire2D/IO/SpriteAtlas/Fsa.h
    include/Fire2D/IO/SpriteAtlas/FsaHeader.h
    include/Fire2D/IO/SpriteAtlas/FsaSpriteEntry.h
    include/Fire2D/Graphics/AtlasSprite.h
    include/Fire2D/Graphics/SpriteAtlas.h
    include/Fire2D/Graphics/AnimationLoopMode.h
    include/Fire2D/Graphics/SpriteAnimation.h
    include/Fire2D/Graphics/SpriteAnimationFrame.h
    include/Fire2D/Scene/SpriteAnimator.h
    include/Fire2D/Animation/Easing.h
    include/Fire2D/Animation/Tween.h
    include/Fire2D/Animation/TweenHandle.h
    include/Fire2D/Animation/TweenImpl.h
    include/Fire2D/Animation/TweenLoopType.h
    include/Fire2D/Animation/TweenManager.h
    include/Fire2D/Animation/SequenceHandle.h
    include/Fire2D/Animation/SequenceImpl.h
    include/Fire2D/IO/Fpck/Fpck.h
    include/Fire2D/IO/Fpck/FpckCodec.h
    include/Fire2D/IO/Fpck/FpckEntry.h
    include/Fire2D/IO/Fpck/FpckHeader.h
    include/Fire2D/IO/Fres/Fres.h
    include/Fire2D/IO/Fres/FresAssetEntry.h
    include/Fire2D/IO/Fres/FresFpckEntry.h
    include/Fire2D/IO/Fres/FresFpckFlags.h
    include/Fire2D/IO/Fres/FresHeader.h
    include/Fire2D/IO/Texture/Texture.h
    include/Fire2D/IO/Texture/TextureFlags.h
    include/Fire2D/IO/Texture/TextureFormat.h
    include/Fire2D/IO/Texture/TextureHeader.h
    include/Fire2D/IO/Manifest/Manifest.h
    include/Fire2D/IO/Manifest/ManifestAssetType.h
    include/Fire2D/IO/Manifest/ManifestEntry.h
    include/Fire2D/IO/Manifest/ManifestHeader.h
    include/Fire2D/Audio/AudioEngine.h
    include/Fire2D/Audio/AudioSource.h
    include/Fire2D/Audio/AudioClip.h
    include/Fire2D/Audio/SoundFont.h
    include/Fire2D/Audio/MidiTrack.h
    include/Fire2D/Tilemap/TileBehavior.h
    include/Fire2D/Tilemap/Tileset.h
    include/Fire2D/Tilemap/Tilemap.h
    include/Fire2D/Shading/ShaderBinary.h
    include/Fire2D/Shading/ShaderAsset.h
    include/Fire2D/RHI/RHITypes.h
    include/Fire2D/RHI/IShader.h
    include/Fire2D/RHI/IBuffer.h
    include/Fire2D/RHI/IPipeline.h
    include/Fire2D/RHI/ITexture.h
    include/Fire2D/RHI/IRenderTarget.h
    include/Fire2D/RHI/IRenderDevice.h
    src/RHI/OpenGL/GLHeaders.h
    src/RHI/OpenGL/GLES3Device.h
    src/RHI/OpenGL/GLES3Shader.h
    src/RHI/OpenGL/GLES3Buffer.h
    src/RHI/OpenGL/GLES3Pipeline.h
    src/RHI/OpenGL/GLES3Texture.h
)

if(FIRE2D_SHARED)
    add_library(Fire2DEngine SHARED ${FIRE2D_SOURCES} ${FIRE2D_HEADERS})
    target_compile_definitions(Fire2DEngine PRIVATE FIRE2D_BUILD_DLL)
else()
    add_library(Fire2DEngine STATIC ${FIRE2D_SOURCES} ${FIRE2D_HEADERS})
    target_compile_definitions(Fire2DEngine PUBLIC FIRE2D_STATIC)
endif()

add_library(Fire2D::Engine ALIAS Fire2DEngine)

generate_export_header(Fire2DEngine
    BASE_NAME FIRE2D
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/include/Fire2D/Fire2DExport.h
)

target_include_directories(Fire2DEngine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ---- stb (stb_image.h и прочие single-header либы nothings/stb) ----
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb)
target_include_directories(Fire2DEngine PRIVATE ${stb_SOURCE_DIR})

# ---- miniaudio (single-header audio device + mixer + decoders) ----
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.21
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(miniaudio)
target_include_directories(Fire2DEngine PRIVATE ${miniaudio_SOURCE_DIR})

# ---- TinySoundFont + TinyMidiLoader (SF2 синтез + MIDI парсер) ----
FetchContent_Declare(
    tinysoundfont
    GIT_REPOSITORY https://github.com/schellingb/TinySoundFont.git
    GIT_TAG        main
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(tinysoundfont)
target_include_directories(Fire2DEngine PRIVATE ${tinysoundfont_SOURCE_DIR})

# ---- GLFW ----
if(EMSCRIPTEN)
    # Порт GLFW3 идёт внутри Emscripten; символы GL — тоже.
    target_link_options(Fire2DEngine PUBLIC
        "-sUSE_GLFW=3"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
    )
else()
    FetchContent_Declare(
        glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG 3.4
        GIT_SHALLOW TRUE
    )
    set(GLFW_BUILD_DOCS      OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES  OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL         OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(glfw)
    target_link_libraries(Fire2DEngine PUBLIC glfw)

    # glad (OpenGL ES 3.0 loader) — только нативно
    FetchContent_Declare(
        glad
        GIT_REPOSITORY https://github.com/Dav1dde/glad.git
        GIT_TAG v2.0.6
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR cmake
    )
    FetchContent_MakeAvailable(glad)
    glad_add_library(glad_gles2 STATIC API gles2=3.0)
    target_link_libraries(Fire2DEngine PUBLIC glad_gles2)
    target_compile_definitions(Fire2DEngine PUBLIC FIRE2D_USE_GLAD)
endif()

if(MSVC)
    target_compile_options(Fire2DEngine PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DEngine PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Vendored lz4 (см. cmake/Fire2DLz4.cmake) — линкуется и в Engine, и в
# Fire2DPackc/Manifestc tools.
target_link_libraries(Fire2DEngine PUBLIC Fire2DLz4)

# -----------------------------------------------------------------------------
# Built-in shaders. Компилируются Fire2DShaderc при билде и встраиваются как
# C++ массивы байт в Fire2DEngine.lib — игре не нужно таскать .shader.bin.
# -----------------------------------------------------------------------------
if(TARGET Fire2DShaderc)
    fire2d_add_shader(TARGET Fire2DEngine
                      SHADER Fire2DEngine/Shaders/Sprite.shader)
    fire2d_add_shader(TARGET Fire2DEngine
                      SHADER Fire2DEngine/Shaders/Line.shader)
    fire2d_add_shader(TARGET Fire2DEngine
                      SHADER Fire2DEngine/Shaders/SDF_Text.shader)
endif()
