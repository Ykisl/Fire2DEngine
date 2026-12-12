// EngineTests - регрессионные тесты НЕ-физических подсистем. Headless (без
// окна и GL), как PhysicsTests. Возвращает число failures (0 = всё зелёное).
//
// Запуск: cmake --build ... --target TestEngine && bin/EngineTests.exe
//
// Покрывает (по файлу на подсистему, см. Suites.h): math/color/easing,
// IO-форматы (round-trip + rejection), asset-cache, scene-graph/lifecycle,
// animation/tween, tilemap, UI-layout/parsers. Render-уровень (нужен GL) - в
// отдельном opt-in таргете.

#include "TestHarness.h"
#include "CrashReport.h"
#include "Suites.h"
#include <Fire2D/Core/Log.h>

#include <cstdio>

namespace Test {
int g_Failures = 0;
int g_Checks   = 0;
}

int main(int, char**) {
    // Без буфера + стек при падении: видно, на каком тесте упало (как RenderTests).
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Test::InstallCrashReport();

    // Движковые логи - шум в headless-тестах (напр. LineBatch без device при
    // Scene::Update). Корректность проверяется через CHECK, не через лог.
    Fire2D::SetLogLevel(Fire2D::LogLevel::Off);

    RunLogTests();
    RunActionTests();

    RunEasingTests();
    RunTileShapeTests();
    RunMathTests();
    RunColorTests();
    RunSceneGraphTests();
    RunComponentTests();
    RunManifestTests();
    RunBehaviourTests();
    RunGameObjectActiveTests();
    RunManagerTests();
    RunDestroyTests();
    RunLifetimeTests();
    RunRendererTests();
    RunSpriteGeometryTests();
    RunFrustumTests();
    RunCullingTests();
    RunTilemapTests();
    RunIoTests();
    RunCompressionTests();
    RunTextureCodecTests();
    RunJsonParseTests();
    RunJsonValueTests();
    RunJsonMappingTests();
    RunJsonFileTests();
    RunLocalizationTests();
    RunShaderBinaryTests();
    RunRayTracingAssetTests();
    RunDeviceFeatureTests();
    RunGraphicsOutputTests();
    RunFrameTests();
    RunAssetCacheTests();
    RunRichTextTests();
    RunRectTransformTests();
    RunSpriteAnimTests();
    RunAnimatorTests();
    RunTweenTests();
    RunLayoutTests();
    RunUiLogicTests();
    RunPathsTests();
    RunPostProcessTests();
    RunPostFxMaskTests();
    RunSpriteMaterialTests();
    RunInstancingTests();
    RunCameraHelperTests();
    RunClipConventionTests();
    RunRenderResolutionTests();
    RunAudioTests();
    RunAudioStreamTests();
    RunSoundAssetTests();
    RunAudioPlayTests();
    RunMeshTests();
    RunTangentTests();
    RunSkinningTests();
    RunSpringBoneTests();
    RunShadowCascadeTests();
    RunHdrTests();
    RunVolumeTests();
    RunReflectionMathTests();
    RunAudioAnalysisTests();
    RunAtlasCookTests();
    RunFontCookTests();
    RunGamepadTests();
    RunTouchTests();
    RunTouchFastTapTest();
    RunTouchTapSlopTest();
    RunInputActionTests();

    std::printf("\n%s: %d/%d checks passed, %d failed\n",
                Test::g_Failures ? "RESULT" : "ALL PASS",
                Test::g_Checks - Test::g_Failures, Test::g_Checks, Test::g_Failures);
    return Test::g_Failures;
}
