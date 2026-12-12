add_executable(TestEngine
    src/Main.cpp
    src/LogTests.cpp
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
    src/FrustumTests.cpp
    src/CullingTests.cpp
    src/TilemapTests.cpp
    src/IoTests.cpp
    src/CompressionTests.cpp
    src/TextureCodecTests.cpp
    src/JsonParseTests.cpp
    src/JsonValueTests.cpp
    src/JsonMappingTests.cpp
    src/JsonFileTests.cpp
    src/LocalizationTests.cpp
    src/ShaderBinaryTests.cpp
    src/RayTracingAssetTests.cpp
    src/DeviceFeatureTests.cpp
    src/GraphicsOutputTests.cpp
    src/FrameTests.cpp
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
    src/MeshTests.cpp
    src/TangentTests.cpp
    src/SkinningTests.cpp
    src/SpringBoneTests.cpp
    src/ShadowCascadeTests.cpp
    src/HdrTests.cpp
    src/ActionTests.cpp
    src/DestroyTests.cpp
    src/LifetimeTests.cpp
    src/VolumeTests.cpp
    src/ReflectionMathTests.cpp
    src/AudioAnalysisTests.cpp
    src/ComponentTests.cpp
    src/ManifestTests.cpp
    src/AtlasCookTests.cpp
    src/FontCookTests.cpp
    src/GamepadTests.cpp
    src/InputActionTests.cpp
    src/TouchTests.cpp
)
target_include_directories(TestEngine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestEngine PRIVATE Fire2D::Engine)

# Эталонные образцы LZ4 (библиотека LZ4 + python-lz4) для CompressionTests:
# наш декодер читает их байт в байт, наш Max сравнивается с HC12.
target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_LZ4_DIR="${CMAKE_CURRENT_SOURCE_DIR}/lz4")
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

# Шрифты: настоящий Fire2DFontc кукает tests/EngineTests/fonts/*.font (лист,
# BMFont; TTF - только если в системе есть Arial) через fire2d_add_font (+ depfile).
if(TARGET Fire2DFontc)
    set(_font_out "${CMAKE_CURRENT_BINARY_DIR}/fonts")
    foreach(_f MiniMono MiniColor MiniMonospace MiniBm)
        fire2d_add_font(TARGET TestEngine ASSET fonts/${_f}.font OUTPUT_DIR "${_font_out}")
    endforeach()
    if(EXISTS "C:/Windows/Fonts/arial.ttf")
        fire2d_add_font(TARGET TestEngine ASSET fonts/ArialPixel.font OUTPUT_DIR "${_font_out}")
        fire2d_add_font(TARGET TestEngine ASSET fonts/ArialSdf.font   OUTPUT_DIR "${_font_out}")
        target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_FONT_TTF=1)
    endif()
    # Шрифты поверх атласов спрайтов: атласы MiniSprites / Items (Fire2DAtlasc) +
    # шрифты рядом, как в паке (шрифт ссылается на атлас относительным путём).
    if(TARGET Fire2DAtlasc)
        fire2d_add_spriteatlases(TARGET TestEngine SOURCE_DIR spritefont OUTPUT_DIR "${_font_out}")
        fire2d_add_font(TARGET TestEngine ASSET spritefont/MiniSprite.font OUTPUT_DIR "${_font_out}")
        fire2d_add_font(TARGET TestEngine ASSET spritefont/MiniHybrid.font OUTPUT_DIR "${_font_out}")
    endif()
    target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_FONT_OUT="${_font_out}")
endif()

# Атласы: настоящий Fire2DAtlasc кукает tests/EngineTests/atlases/*.spriteatlas
# (готовый лист как есть + перепаковка) через fire2d_add_spriteatlases (+ depfile).
if(TARGET Fire2DAtlasc)
    set(_atlas_out "${CMAKE_CURRENT_BINARY_DIR}/atlases")
    fire2d_add_spriteatlases(TARGET TestEngine SOURCE_DIR atlases OUTPUT_DIR "${_atlas_out}")
    target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_ATLAS_OUT="${_atlas_out}")
endif()

# Отдельный спрайт: настоящий Fire2DSpritec кукает sprites/Hero.sprite (.fspr + .ftex).
if(TARGET Fire2DSpritec)
    set(_sprite_out "${CMAKE_CURRENT_BINARY_DIR}/sprites")
    fire2d_add_sprite(TARGET TestEngine ASSET sprites/Hero.sprite OUTPUT_DIR "${_sprite_out}")
    target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_SPRITE_OUT="${_sprite_out}")
endif()

# 3D-модели: настоящий Fire2DMeshc кукает glTF / OBJ / FBX-фикстуры, MeshTests
# читает .fmesh из FIRE2D_TEST_MESH_OUT. Базовые - через fire2d_add_mesh
# (покрывает CMake-хелпер и depfile), вариации - прямыми командами.
if(TARGET Fire2DMeshc)
    set(_mesh_src "${CMAKE_CURRENT_SOURCE_DIR}/meshes")
    set(_mesh_out "${CMAKE_CURRENT_BINARY_DIR}/meshes")
    fire2d_add_mesh(TARGET TestEngine ASSET meshes/Hierarchy.gltf      OUTPUT_DIR "${_mesh_out}")
    fire2d_add_mesh(TARGET TestEngine ASSET meshes/Cube.obj            OUTPUT_DIR "${_mesh_out}")
    fire2d_add_mesh(TARGET TestEngine ASSET meshes/ZUpCentimeters.fbx  OUTPUT_DIR "${_mesh_out}")
    fire2d_add_mesh(TARGET TestEngine ASSET meshes/Skinned.fbx         OUTPUT_DIR "${_mesh_out}")
    fire2d_add_mesh(TARGET TestEngine ASSET meshes/PbrMaps.gltf        OUTPUT_DIR "${_mesh_out}")

    set(_mesh_variants
        "Cube.obj|Cube_embed.fmesh|--embed-textures"
        "ZUpCentimeters.fbx|ZUpCentimeters_x2.fmesh|--scale 2"
        "Skinned.fbx|Skinned_hidden.fmesh|--include Strip --include Hidden"
        "Skinned.fbx|Skinned_noshape.fmesh|--exclude-shape Smi*"
        "Skinned.fbx|Skinned_weights.fmesh|--include Strip --include Collar --weights-from Collar=Strip")
    set(_mesh_variant_outs)
    foreach(_v IN LISTS _mesh_variants)
        string(REPLACE "|" ";" _parts "${_v}")
        list(GET _parts 0 _in)
        list(GET _parts 1 _outName)
        list(GET _parts 2 _argline)
        separate_arguments(_args UNIX_COMMAND "${_argline}")
        add_custom_command(
            OUTPUT  "${_mesh_out}/${_outName}"
            COMMAND $<TARGET_FILE:Fire2DMeshc> --input "${_mesh_src}/${_in}"
                    --output "${_mesh_out}/${_outName}" ${_args}
            DEPENDS "${_mesh_src}/${_in}" Fire2DMeshc
            COMMENT "Fire2DMeshc: ${_outName} (test fixture)"
            VERBATIM)
        list(APPEND _mesh_variant_outs "${_mesh_out}/${_outName}")
    endforeach()
    add_custom_target(TestEngine_MeshVariants DEPENDS ${_mesh_variant_outs})
    add_dependencies(TestEngine TestEngine_MeshVariants)

    target_compile_definitions(TestEngine PRIVATE
        FIRE2D_TEST_MESH_SRC="${_mesh_src}"
        FIRE2D_TEST_MESH_OUT="${_mesh_out}")
endif()

# Манифест: настоящий Fire2DManifestc кукает фикстуру (параметры texture-записей).
if(TARGET Fire2DManifestc)
    set(_man_src "${CMAKE_CURRENT_SOURCE_DIR}/manifests/Options.manifest")
    set(_man_out "${CMAKE_CURRENT_BINARY_DIR}/manifests")
    add_custom_command(
        OUTPUT  "${_man_out}/Options.fam"
        COMMAND $<TARGET_FILE:Fire2DManifestc> --input "${_man_src}" --output "${_man_out}/Options.fam"
        DEPENDS "${_man_src}" Fire2DManifestc
        COMMENT "Fire2DManifestc: Options.fam (test fixture)"
        VERBATIM)
    add_custom_target(TestEngine_Manifests DEPENDS "${_man_out}/Options.fam")
    add_dependencies(TestEngine TestEngine_Manifests)
    target_compile_definitions(TestEngine PRIVATE FIRE2D_TEST_MANIFEST_OUT="${_man_out}")
endif()

# Шейдеры трассировки лучей RenderTests - фикстуры отражения .frt (RayTracingAssetTests).
foreach(_rt RtSurface RtShadow)
    fire2d_add_raytracing_shader(TARGET TestEngine MODE EMBED
        SHADER "${CMAKE_CURRENT_SOURCE_DIR}/../RenderTests/raytracing/${_rt}.raytrace")
endforeach()
