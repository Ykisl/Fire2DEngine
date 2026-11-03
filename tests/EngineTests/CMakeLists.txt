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
