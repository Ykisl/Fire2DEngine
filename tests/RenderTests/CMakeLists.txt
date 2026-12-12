add_executable(TestRender
    src/Main.cpp
    src/ApplicationTests.cpp
    src/LightingTests.cpp
    src/ShadowTests.cpp
    src/AmbientOcclusionTests.cpp
    src/ShaderPassTests.cpp
    src/UnlitTests.cpp
    src/PbrTests.cpp
    src/HdrTests.cpp
    src/ReflectionTests.cpp
    src/VolumetricFogTests.cpp
    src/LensFlareTests.cpp
    src/TextureCompressionTests.cpp
    src/SkinnedMeshTests.cpp
    src/TextTests.cpp
    src/DebugDrawTests.cpp
    src/CullingTests.cpp
    src/RayTracingTests.cpp
    src/DeviceFeatureTests.cpp
    src/AsyncManifestTests.cpp
)
target_include_directories(TestRender PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestRender PRIVATE Fire2D::Engine)
set_target_properties(TestRender PROPERTIES OUTPUT_NAME "RenderTests")

# Шрифты для TextTests - фикстуры EngineTests, кукаются настоящим Fire2DFontc
# (TTF - только если в системе есть Arial).
if(TARGET Fire2DFontc)
    set(_font_src "${CMAKE_CURRENT_SOURCE_DIR}/../EngineTests/fonts")
    set(_font_out "${CMAKE_CURRENT_BINARY_DIR}/fonts")
    foreach(_f MiniMono MiniColor MiniBm)
        fire2d_add_font(TARGET TestRender ASSET "${_font_src}/${_f}.font" OUTPUT_DIR "${_font_out}")
    endforeach()
    # Sprite-шрифт поверх атласа (рядом, как в паке).
    if(TARGET Fire2DAtlasc)
        set(_sf_src "${CMAKE_CURRENT_SOURCE_DIR}/../EngineTests/spritefont")
        fire2d_add_spriteatlases(TARGET TestRender SOURCE_DIR "${_sf_src}" OUTPUT_DIR "${_font_out}")
        fire2d_add_font(TARGET TestRender ASSET "${_sf_src}/MiniSprite.font" OUTPUT_DIR "${_font_out}")
        fire2d_add_font(TARGET TestRender ASSET "${_sf_src}/MiniHybrid.font" OUTPUT_DIR "${_font_out}")
        target_compile_definitions(TestRender PRIVATE FIRE2D_TEST_SPRITE_FONT=1)
    endif()
    if(EXISTS "C:/Windows/Fonts/arial.ttf")
        fire2d_add_font(TARGET TestRender ASSET "${_font_src}/ArialSdf.font" OUTPUT_DIR "${_font_out}")
        target_compile_definitions(TestRender PRIVATE FIRE2D_TEST_FONT_TTF=1)
    endif()
    target_compile_definitions(TestRender PRIVATE FIRE2D_TEST_FONT_OUT="${_font_out}")
endif()

# Модель с текстурой для LightingTests: Cube.obj (фикстура EngineTests) -
# вариант со вшитой текстурой и вариант со ссылкой "Tex/checker.png" (картинка
# копируется рядом с .fmesh, как её положил бы пак).
if(TARGET Fire2DMeshc)
    set(_src "${CMAKE_CURRENT_SOURCE_DIR}/../EngineTests/meshes")
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/meshes")
    configure_file("${_src}/Tex/checker.png" "${_out}/Tex/checker.png" COPYONLY)
    set(_outs)
    foreach(_v "Cube.fmesh|" "Cube_embed.fmesh|--embed-textures")
        string(REPLACE "|" ";" _parts "${_v}")
        list(GET _parts 0 _name)
        list(GET _parts 1 _flag)
        add_custom_command(
            OUTPUT  "${_out}/${_name}"
            COMMAND $<TARGET_FILE:Fire2DMeshc> --input "${_src}/Cube.obj"
                    --output "${_out}/${_name}" ${_flag}
            DEPENDS "${_src}/Cube.obj" "${_src}/Cube.mtl" "${_src}/Tex/checker.png" Fire2DMeshc
            COMMENT "Fire2DMeshc: ${_name} (render test fixture)"
            VERBATIM)
        list(APPEND _outs "${_out}/${_name}")
    endforeach()
    add_custom_command(
        OUTPUT  "${_out}/Skinned.fmesh"
        COMMAND $<TARGET_FILE:Fire2DMeshc> --input "${_src}/Skinned.fbx" --output "${_out}/Skinned.fmesh"
        DEPENDS "${_src}/Skinned.fbx" Fire2DMeshc
        COMMENT "Fire2DMeshc: Skinned.fmesh (render test fixture)"
        VERBATIM)
    list(APPEND _outs "${_out}/Skinned.fmesh")
    add_custom_command(
        OUTPUT  "${_out}/PbrMaps.fmesh"
        COMMAND $<TARGET_FILE:Fire2DMeshc> --input "${_src}/PbrMaps.gltf" --output "${_out}/PbrMaps.fmesh"
        DEPENDS "${_src}/PbrMaps.gltf" Fire2DMeshc
        COMMENT "Fire2DMeshc: PbrMaps.fmesh (render test fixture)"
        VERBATIM)
    list(APPEND _outs "${_out}/PbrMaps.fmesh")
    add_custom_target(TestRender_Meshes DEPENDS ${_outs})
    add_dependencies(TestRender TestRender_Meshes)
    target_compile_definitions(TestRender PRIVATE FIRE2D_TEST_MESH_OUT="${_out}")
endif()

# Тест-фикстура TextureCompression: биты half побайтно в RGBA8 (kShader_HalfBits).
fire2d_add_shader(TARGET TestRender SHADER shaders/HalfBits.shader MODE EMBED SYMBOL HalfBits)
# ShaderPasses: свои pass'ы LightMode + #pragma lighting (kShader_CustomPasses).
fire2d_add_shader(TARGET TestRender SHADER shaders/CustomPasses.shader MODE EMBED SYMBOL CustomPasses)

# Шейдеры трассировки лучей - встроены (kRayTracingShader_<имя>).
foreach(_rt RtBasic RtSurface RtShadow)
    fire2d_add_raytracing_shader(TARGET TestRender SHADER "${CMAKE_CURRENT_SOURCE_DIR}/raytracing/${_rt}.raytrace" MODE EMBED)
endforeach()
