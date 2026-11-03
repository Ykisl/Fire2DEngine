add_executable(TestEngine
    src/Main.cpp
    src/EasingTests.cpp
    src/TileShapeTests.cpp
    src/MathTests.cpp
    src/ColorTests.cpp
    src/SceneGraphTests.cpp
    src/BehaviourTests.cpp
    src/GameObjectActiveTests.cpp
    src/ManagerTests.cpp
    src/RendererTests.cpp
    src/SpriteGeometryTests.cpp
    src/TilemapTests.cpp
    src/IoTests.cpp
    src/ShaderBinaryTests.cpp
    src/AssetCacheTests.cpp
    src/RichTextTests.cpp
    src/RectTransformTests.cpp
    src/SpriteAnimTests.cpp
    src/AnimatorTests.cpp
    src/TweenTests.cpp
    src/LayoutTests.cpp
    src/UiLogicTests.cpp
    src/PathsTests.cpp
    src/PostProcessTests.cpp
    src/PostFxMaskTests.cpp
    src/SpriteMaterialTests.cpp
    src/InstancingTests.cpp
    src/CameraHelperTests.cpp
    src/ClipConventionTests.cpp
    src/RenderResolutionTests.cpp
    src/AudioTests.cpp
    src/AudioStreamTests.cpp
    src/SoundAssetTests.cpp
    src/AudioPlayTests.cpp
)
target_include_directories(TestEngine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestEngine PRIVATE Fire2D::Engine)
set_target_properties(TestEngine PROPERTIES OUTPUT_NAME "EngineTests")

# Тест-фикстура: шейдер с blend/blendop, кукается реальным Fire2DShaderc и
# встраивается (kShader_BlendOpTest). ShaderBinaryTests проверяет round-trip.
fire2d_add_shader(TARGET TestEngine SHADER shaders/BlendOpTest.shader
                  MODE EMBED SYMBOL BlendOpTest)

# Звуковые фикстуры: настоящий Fire2DSoundc кукает их при билде, SoundAssetTests
# читает .fsnd из FIRE2D_TEST_SOUND_OUT. Дефолтные варианты - через
# fire2d_add_sound (покрывает CMake-хелпер), вариации того же исходника - прямыми
# командами (dedup хелпера пропустил бы повторный ASSET).
if(TARGET Fire2DSoundc)
    set(_snd_src "${CMAKE_CURRENT_SOURCE_DIR}/sounds")
    set(_snd_out "${CMAKE_CURRENT_BINARY_DIR}/sounds")
    fire2d_add_sound(TARGET TestEngine ASSET sounds/ToneLoop.wav   OUTPUT_DIR "${_snd_out}")
    fire2d_add_sound(TARGET TestEngine ASSET sounds/StereoLoop.ogg OUTPUT_DIR "${_snd_out}")

    set(_variants
        "ToneLoop.wav|ToneLoop_pcm16.fsnd|--codec pcm16"
        "ToneLoop.wav|ToneLoop_processed.fsnd|--trim --sample-rate 48000 --normalize -1 --load stream"
        "StereoLoop.ogg|StereoLoop_mono.fsnd|--codec qoa --mono --loop-start 0.5"
        "ToneLoop.wav|ToneLoop_compressed.fsnd|--load compressed"
        "StereoLoop.ogg|StereoLoop_stream.fsnd|--load stream")
    set(_variant_outs)
    foreach(_v IN LISTS _variants)
        string(REPLACE "|" ";" _parts "${_v}")
        list(GET _parts 0 _in)
        list(GET _parts 1 _outName)
        list(GET _parts 2 _argline)
        separate_arguments(_args UNIX_COMMAND "${_argline}")
        add_custom_command(
            OUTPUT  "${_snd_out}/${_outName}"
            COMMAND $<TARGET_FILE:Fire2DSoundc> --input "${_snd_src}/${_in}"
                    --output "${_snd_out}/${_outName}" ${_args}
            DEPENDS "${_snd_src}/${_in}" Fire2DSoundc
            COMMENT "Fire2DSoundc: ${_outName} (test fixture)"
            VERBATIM)
        list(APPEND _variant_outs "${_snd_out}/${_outName}")
    endforeach()
    add_custom_target(TestEngine_SoundVariants DEPENDS ${_variant_outs})
    add_dependencies(TestEngine TestEngine_SoundVariants)

    target_compile_definitions(TestEngine PRIVATE
        FIRE2D_TEST_SOUND_SRC="${_snd_src}"
        FIRE2D_TEST_SOUND_OUT="${_snd_out}")
endif()
