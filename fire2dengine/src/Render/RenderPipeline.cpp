#include "Fire2D/Render/RenderPipeline.h"
#include "Fire2D/Render/IRenderHost.h"

#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/Camera.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/CameraClearFlags.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/OccluderStencil.h"          // StencilDisabled
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Graphics/PostProcess/PostFxMask.h"
#include "Fire2D/Graphics/SceneColorGrab.h"
#include "Fire2D/Graphics/DepthGrab.h"
#include "Fire2D/Graphics/ShadowMap.h"
#include "Fire2D/Graphics/PostProcess/Bloom.h"
#include "Fire2D/Graphics/PostProcess/BloomRenderer.h"
#include "Fire2D/Graphics/PostProcess/ColorGrading.h"
#include "Fire2D/Graphics/PostProcess/ColorGradingLutRenderer.h"
#include "Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h"
#include "Fire2D/Graphics/LensFlareRenderer.h"
#include "Fire2D/Scene/LensFlare.h"
#include "Fire2D/Render/DepthNormalsPass.h"
#include "Fire2D/Render/ShadowPass.h"
#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"
#include "Fire2D/Scene/VolumeManager.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Render {

void RenderPipeline::RenderView(const RenderFrameContext& ctx) {
    auto callback = std::move(ctx.scene->m_OnAfterOpaque);
    auto shadows = ctx.scene->m_ShadowFrame;
    const auto color = Graphics::SceneColorTexture();
    const auto depth = Graphics::CameraDepthTexture();
    const auto ao = Graphics::GlobalTexture(Graphics::kAmbientOcclusionTextureName);
    const auto map = Graphics::GlobalTexture(Graphics::kShadowMapTextureName);
    Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
    RenderShadows(ctx);
    RenderScreenCamera(ctx);
    ctx.scene->m_OnAfterOpaque = std::move(callback);
    ctx.scene->m_ShadowFrame = shadows;
    Graphics::SetGlobalTexture(Graphics::kShadowMapTextureName, map);
    Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, ao);
    Graphics::SetCameraDepthTexture(depth);
    Graphics::SetSceneColorTexture(color);
}

void RenderPipeline::Render(const RenderFrameContext& ctx) {
    // AO кадра появляется только у экранной камеры; до неё (тени, target-камеры) -
    // без затенения: материал получает белую текстуру.
    Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
    { FIRE2D_PROFILE_SCOPE("Shadows");        RenderShadows(ctx); }        // карта теней -> _ShadowMap + тени LightConstants
    { FIRE2D_PROFILE_SCOPE("Target cameras"); RenderTargetCameras(ctx); }  // target-камеры -> их RT (до основного прохода)
    { FIRE2D_PROFILE_SCOPE("Screen camera");  RenderScreenCamera(ctx); }   // экранная камера + present (+ ServicePendingCapture via host)
}

void RenderPipeline::ApplyCameraClear(const RenderFrameContext&    ctx,
                                      const Graphics::BaseCamera*   cam,
                                      const Fire2D::Color&          resolvedBg,
                                      std::uint32_t                 extraClearBits,
                                      bool                          forceDepthClear, bool hdr) {
    using CF = Graphics::CameraClearFlags;
    CF mode = cam ? cam->clearFlags : CF::SolidColor;

    std::uint32_t flags = extraClearBits;   // напр. ClearFlag_Stencil (occluder mask)
    switch (mode) {
        case CF::Skybox:
        case CF::SolidColor:
            ctx.device->SetClearColor(resolvedBg);          // уже color-space resolved
            flags |= RHI::ClearFlag_Color | RHI::ClearFlag_Depth;
            break;
        case CF::Depth:
            flags |= RHI::ClearFlag_Depth;                  // color остаётся как был
            break;
        case CF::Nothing:
            if (forceDepthClear) flags |= RHI::ClearFlag_Depth; // screen: никогда не пропускаем depth
            break;                                           // иначе color+depth сохраняются
    }

    if (flags) ctx.device->Clear(flags);   // depth-mask-safe (GLES3Device::Clear, фикс 9e6600f)

    if (mode == CF::Skybox && ctx.scene)
        m_SkyboxPass.Render(ctx.scene->renderSettings, *cam, hdr);
}

void RenderPipeline::RenderShadows(const RenderFrameContext& ctx) {
    ctx.device->SetInvertCulling(false);
    // Освещаемый шейдер всегда видит валидную карту (пустую, если теней нет).
    Graphics::EnsureShadowMapBound();
    if (!ctx.shadowPass || !ctx.scene) return;
    // Каскады - под вьюпорт, в который экранная камера нарисует кадр.
    const bool     fixedRes = ctx.renderW != 0 && ctx.renderH != 0;
    const uint32_t W = fixedRes ? ctx.renderW : ctx.screenW;
    const uint32_t H = fixedRes ? ctx.renderH : ctx.screenH;
    ctx.shadowPass->Render(*ctx.scene, Graphics::MainCamera(), W, H);
}

void RenderPipeline::RenderTargetCameras(const RenderFrameContext& ctx) {
    Scene* scene = ctx.scene;
    if (!scene) return;
    // Камеры с targetTexture рисуют ПЕРВЫМИ, чтобы их RT были заполнены до того,
    // как основной проход сэмплит их в этом же кадре. Порядок - регистрации
    // (instantiate для созданных-один-раз; см. CameraManager про re-enable).
    // CameraMgr().Active() вместо per-frame FindComponentsOfType-скана.
    scene->CameraMgr().Compact();   // убрать lazy-null слоты до итерации
    const auto& cams = scene->CameraMgr().Active();
    bool any = false;
    for (Camera* cam : cams) {
        if (!cam) continue;
        if (!cam->targetTexture) continue;
        if (cam->gameObject && !cam->gameObject->IsActiveInHierarchy()) continue;
        if (m_RenderingTarget == cam->targetTexture.get()) continue;  // single-level guard
        any = true;
        break;
    }
    if (!any) return;   // быстрый выход: нет target-камер

    Graphics::BaseCamera* savedMain = Graphics::MainCamera();
    // Захваты прошлого кадра экранной камеры - не для target-камер (отражение
    // увидело бы чужую глубину): пусто, материалы берут свои значения по умолчанию.
    Graphics::SetSceneColorTexture(nullptr);
    Graphics::SetCameraDepthTexture(nullptr);
    // Захваты цвета/глубины между opaque и transparent (m_OnAfterOpaque) - только
    // для экранной камеры: колбэк прошлого кадра перепривязал бы render target на
    // кадр экрана посреди прохода target-камеры (её прозрачное ушло бы не туда).
    // RenderScreenCamera ставит его заново каждый кадр.
    scene->m_OnAfterOpaque = {};
    for (Camera* cam : cams) {
        if (!cam) continue;
        auto rt = cam->targetTexture;                       // shared_ptr - не данглит
        if (!rt) continue;
        if (cam->gameObject && !cam->gameObject->IsActiveInHierarchy()) continue;
        if (m_RenderingTarget == rt.get()) continue;        // не рендерим в RT, в который уже рендерим
        m_RenderingTarget = rt.get();

        cam->SetViewport(rt->Width(), rt->Height());        // aspect от RT, не окна
        if (cam->onPreRender) {                             // зеркало/портал - поза кадра:
            Graphics::SetMainCamera(savedMain);             // главная - экранная, не прошлая target
            cam->onPreRender();
        }
        Graphics::SetMainCamera(cam);                       // Scene::Render читает MainCamera()
        ctx.device->BindRenderTarget(rt->Handle());         // auto-viewport = RT size
        // Полная write-маска перед clear (см. основной проход: stale stencil/depth
        // mask от предыдущей камеры замаскировал бы glClear в no-op).
        ctx.device->SetStencilState(Graphics::StencilDisabled());
        // clearFlags/backgroundColor интерпретируются единым ApplyCameraClear.
        // forceDepthClear=false: user-owned RT - Nothing/Depth честно уважаются.
        const Fire2D::Color bg = Graphics::ColorPipeline::LinearEnabled()
            ? Graphics::ColorPipeline::ToRender(cam->backgroundColor)
            : cam->backgroundColor;
        ApplyCameraClear(ctx, cam, bg, /*extraClearBits=*/0, /*forceDepthClear=*/false,
                         rt->AsTexture() && rt->AsTexture()->Format() == RHI::PixelFormat::RGBA16F);

        // Зеркальная камера (отражение) переворачивает обход граней.
        FIRE2D_PROFILE_SCOPE(cam->gameObject && !cam->gameObject->name.empty() ? cam->gameObject->name : std::string("Camera"));
        ctx.device->SetInvertCulling(cam->IsMirrored());
        scene->Render();                                    // полный 3-bucket проход в RT
        ctx.device->SetInvertCulling(false);
        rt->Resolve();                                      // MSAA resolve; no-op для samples=1
        if (cam->onPostRender) cam->onPostRender();         // обработка результата (пирамида и т.п.)

        m_RenderingTarget = nullptr;
    }
    Graphics::SetMainCamera(savedMain);                     // вернуть камеру сцены
    ctx.device->BindRenderTarget(nullptr);                  // основной путь ре-биндит sceneRT/backbuffer
}

void RenderPipeline::RenderScreenCamera(const RenderFrameContext& ctx) {
    Scene* scene = ctx.scene;
    IRenderHost* host = ctx.host;

    // Фиксированное внутреннее разрешение: сцена рисуется в RT renderW x renderH,
    // present масштабирует его в окно (host->PresentFrame). Иначе - размер экрана.
    const bool     fixedRes = ctx.renderW != 0 && ctx.renderH != 0;
    const uint32_t W = fixedRes ? ctx.renderW : ctx.screenW;
    const uint32_t H = fixedRes ? ctx.renderH : ctx.screenH;

    Graphics::BaseCamera* mainCam = Graphics::MainCamera();
    if (mainCam) mainCam->SetViewport(W, H);

    // Объёмы кадра (Volume): смешать по позиции экранной камеры - AO, туман,
    // bloom, тонмаппер и цветокоррекция ниже берут значения из её стека.
    if (mainCam) scene->VolumeMgr().Evaluate(mainCam->volumeStack, mainCam->Position(), mainCam->volumeLayerMask);
    const Graphics::VolumeStack& volumes = mainCam ? mainCam->volumeStack : m_NoVolumes;

    // Фон экрана = MainCamera->backgroundColor (Unity Camera.backgroundColor) -
    // единая политика с target-камерами, без отдельного Scene-поля. Нет камеры
    // (пустая сцена / до первого MakeMain) → Black fallback.
    const Fire2D::Color screenBgRaw =
        mainCam ? mainCam->backgroundColor : Fire2D::Color::Black();

    const RHI::Viewport vp{ 0, 0, (int)W, (int)H };
    const RHI::Viewport screenVp{ 0, 0, (int)ctx.screenW, (int)ctx.screenH };

    // Экранный AO (override AmbientOcclusion): глубина и нормали непрозрачного до
    // основного прохода -> GTAO -> глобальная текстура для освещаемых шейдеров.
    const auto& aoSettings = volumes.Get<Graphics::AmbientOcclusion>();
    bool aoBound = false;
    if (mainCam && aoSettings.IsActive() && ctx.depthNormals && ctx.ambientOcclusion) {
        FIRE2D_PROFILE_SCOPE("Ambient occlusion");
        bool ready = false;
        {
            FIRE2D_PROFILE_SCOPE("Depth normals");
            ready = ctx.depthNormals->Render(*scene, *mainCam, W, H);
        }
        if (ready) {
            FIRE2D_PROFILE_SCOPE("GTAO");
            if (auto ao = ctx.ambientOcclusion->Render(ctx.depthNormals->Normals(), ctx.depthNormals->Depth(),
                                                       W, H, aoSettings, *mainCam)) {
                Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, std::move(ao));
                aoBound = true;
            }
        }
    }

    // RT-путь активен если включён linear-пайплайн ЛИБО есть активные post-
    // эффекты (пост форсит scene→RT независимо от linear-toggle). Формат RT:
    // linear → RGBA8_SRGB (перцептуальный store, как раньше), non-linear+post
    // → RGBA8 (сырой store, без sRGB-кодирования). Если RT не создался -
    // fallback на legacy прямой рендер в backbuffer.
    const bool linear   = Graphics::ColorPipeline::LinearEnabled();
    // Туман объёмов - эффект движка первым в цепочке пост-обработки.
    const bool fogActive = ctx.fog && ctx.fog->IsActive(volumes);
    const bool needPost  = fogActive || ctx.postStack->HasActiveEffects(volumes);
    // HDR (Camera.allowHDR): сцена в RGBA16F - яркость выше 1 доживает до bloom
    // и тонмаппера. Только linear-пайплайн и устройство с float-целями.
    const bool floatRT = ctx.device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat);
    bool hdr           = linear && mainCam && mainCam->allowHDR && floatRT;
    const RHI::PixelFormat sceneFmt = hdr    ? RHI::PixelFormat::RGBA16F
                                    : linear ? RHI::PixelFormat::RGBA8_SRGB
                                             : RHI::PixelFormat::RGBA8;
    // Refraction: материал с grabsSceneColor требует scene-color grab (Unity
    // _CameraOpaqueTexture) - форсит RT-путь даже без linear/post.
    const bool needGrab = scene->NeedsSceneColorGrab();
    // _CameraDepthTexture (Unity Camera.depthTextureMode): снимок opaque-depth
    // после Pass1 - тоже форсит RT-путь. При этом sceneRT ОБЯЗАН иметь stencil
    // (DEPTH24_STENCIL8), чтобы BlitDepth в DepthGrab-текстуру (тоже
    // DEPTH24_STENCIL8) имел совпадающий depth-формат (GL-требование) - см. DepthGrab.
    // Туман маршит до глубины сцены - снимок глубины и без depthTextureMode.
    const bool needDepth = fogActive || (mainCam &&
        mainCam->depthTextureMode != Graphics::BaseCamera::DepthTextureMode::None);
    // hasStencil когда post (occluder mask) ЛИБО depth-grab (формат-match блита).
    // Legacy/linear-only путь без обоих остаётся без stencil - байт-идентичен.
    // Фиксированное разрешение тоже форсит RT: backbuffer другого размера.
    // Resolve before FinalPost. Depth copies and the shared-stencil post mask
    // require single-sample depth. Keep sprite-only cameras pixel exact.
    uint32_t samples = 1;
    if (mainCam && mainCam->allowMSAA && !needPost && !needDepth && !needGrab &&
        ctx.device->IsFeatureSupported(RHI::DeviceFeature::MultisampleRenderTargets)) {
        for (auto* renderer : scene->RendererMgr().Active()) {
            auto* mesh = dynamic_cast<MeshRenderer*>(renderer);
            if (mesh && mesh->mesh && mainCam->cullingMask.Includes(mesh->renderLayer) &&
                mesh->gameObject && mesh->gameObject->IsAlive() && mesh->gameObject->IsActiveInHierarchy()) {
                samples = 4;
                break;
            }
        }
    }
    bool useRT = (fixedRes || linear || needPost || needGrab || needDepth || samples > 1)
                     && host->EnsureSceneRT(W, H, sceneFmt,
                                            /*hasStencil=*/needPost || needDepth, samples);
    if (ctx.offscreen && !useRT && hdr) {
        hdr = false;
        useRT = host->EnsureSceneRT(W, H, RHI::PixelFormat::RGBA8_SRGB, needPost || needDepth, samples);
    }
    if (ctx.offscreen && !useRT) return; // Never fall through to the window.

#ifndef NDEBUG
    // Footgun-варн: экранная камера с clearFlags, пропускающим COLOR-clear, при
    // рендере в движковый sceneRT (linear/post) - цвет undefined в 1-м кадре и
    // сэмплит прошлый кадр дальше (depth всё равно чистится, forceDepthClear).
    // Легитимно только для trail/composite-эффектов. One-shot.
    if (useRT) {
        if (auto* sc = mainCam;
            sc && sc->clearFlags != Graphics::CameraClearFlags::SolidColor
               && sc->clearFlags != Graphics::CameraClearFlags::Skybox) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                FIRE2D_WARN("Screen camera clearFlags skips color-clear while rendering "
                            "into the engine sceneRT (linear/post): color is undefined "
                            "frame 1, samples previous frame after. OK only for trails.");
            }
        }
    }
#endif

    // Scene-color grab callback ставится на сцену ТОЛЬКО на RT-пути (в backbuffer
    // грабить нечего). Clear-at-frame-start: no-grab кадр не должен сэмплить
    // stale-grab прошлого кадра. Callback фаерится в Scene::Render между Pass1/Pass2.
    Graphics::SetSceneColorTexture(nullptr);
    Graphics::SetCameraDepthTexture(nullptr);
    const bool doColorGrab = useRT && needGrab;
    const bool doDepthGrab = useRT && needDepth;
    if (doColorGrab || doDepthGrab || aoBound) {
        auto* cgrab = ctx.sceneColorGrab;
        auto* dgrab = ctx.depthGrab;
        scene->m_OnAfterOpaque = [host, cgrab, dgrab, doColorGrab, doDepthGrab, aoBound, W, H] {
            // Экранный AO - только непрозрачным (как URP): полупрозрачных нет в
            // глубине кадра, AO там - поверхности позади. Дальше - белая (без AO).
            if (aoBound) Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
            // Оба снимка между Pass1/Pass2; каждый Grab ребиндит sceneRT в конце,
            // поэтому Pass2 продолжает в sceneRT независимо от порядка вызовов.
            if (doColorGrab)
                Graphics::SetSceneColorTexture(
                    cgrab->Grab(host->SceneRT()->Handle(), W, H, host->SceneRTFmt()));
            if (doDepthGrab)
                Graphics::SetCameraDepthTexture(
                    dgrab->Grab(host->SceneRT()->Handle(), W, H));
        };
    } else {
        scene->m_OnAfterOpaque = {};
    }

    if (!useRT) {
        // ── LEGACY-путь (linear OFF, нет post): байт-в-байт как раньше ──────
        ctx.device->SetViewport(vp);
        // Фон экрана = MainCamera->backgroundColor. linear OFF в этой ветке -
        // цвет пишется как есть (gamma-space store), как раньше. Дефолт
        // clearFlags=SolidColor -> Clear(Color|Depth). forceDepthClear: движковый
        // backbuffer всегда чистит depth.
        ApplyCameraClear(ctx, mainCam, screenBgRaw,
                         /*extraClearBits=*/0, /*forceDepthClear=*/true);
        // Сцена: единый sorted-проход по m_RendererMgr.Active() (см. Scene::Render).
        ctx.device->SetInvertCulling(mainCam && mainCam->IsMirrored());
        scene->Render();
        ctx.device->SetInvertCulling(false);
        // Инфраструктурный оверлей (ImGui, debug) - Application-уровень.
        host->DrawOverlay();
        host->ServicePendingCapture();   // backbuffer (FBO 0) несёт финальный кадр
        return;
    }

    // ── RT-путь (linear ИЛИ активный post) ──────────────────────────────────
    ctx.device->BindRenderTarget(host->SceneRT()->Handle());  // auto-viewport = RT size
    // backgroundColor линеаризуется ТОЛЬКО под linear (operand в linear-
    // пространстве sRGB8-RT; glClear кодирует linear→sRGB на store). Под
    // non-linear RT - сырой цвет (gamma-space store), как в legacy.
    const Fire2D::Color bg = linear
        ? Graphics::ColorPipeline::ToRender(screenBgRaw)
        : screenBgRaw;
    std::uint32_t extra = 0;
    if (needPost) {
        // sceneRT имеет stencil (occluder mask) - сбрасываем occluder-биты в 0
        // каждый кадр. StencilDisabled восстанавливает полную write-маску
        // (ApplyStencilState contract); иначе writeMask=0, оставшийся от резолва
        // прошлого кадра, замаскировал бы glClear(stencil) в no-op.
        ctx.device->SetStencilState(Graphics::StencilDisabled());
        extra |= RHI::ClearFlag_Stencil;
    }
    // forceDepthClear=true: движковый sceneRT всегда чистит depth (Nothing/Depth
    // на экранной камере не должны воскресить masked-depth баг).
    ApplyCameraClear(ctx, mainCam, bg, extra, /*forceDepthClear=*/true, hdr);
    if (ctx.beforeWorld) ctx.beforeWorld();

    ctx.device->SetInvertCulling(mainCam && mainCam->IsMirrored());
    {
        FIRE2D_PROFILE_SCOPE("Scene");
        scene->Render();
    }
    ctx.device->SetInvertCulling(false);
    host->DrawOverlay();        // оверлей рисуется ВНУТРИ sceneRT (консистентно)
    host->SceneRT()->Resolve();

    // sceneRT сэмпл даёт linear под linear-пайплайном (RGBA8_SRGB авто-декод),
    // иначе gamma-space (RGBA8). Пост-цепочка сохраняет это цвет-пространство.
    Graphics::PostProcessResult finalFrame;
    if (needPost) {
        // INVARIANT: MainCamera остаётся камерой сцены (Execute гардит null) -
        // EngineConstants (u_InvViewProj) во время post отражают мир сцены.
        // Рабочий формат интермедиатов:
        //  - linear + float-RT есть: RGBA16F - истинная linear-цепочка без
        //    per-stage 8-бит requantization (нет banding в градиентах);
        //  - linear, float-RT нет (GLES3/WebGL2 без EXT_color_buffer_float):
        //    RGBA8_SRGB - тоже linear-цепочка (sRGB сэмпл авто-декодит / store
        //    кодит), но 8-бит perceptual точность per stage. Не молчим о no-post;
        //  - non-linear: RGBA8 (gamma-space, как сцена).
        const RHI::PixelFormat workFmt =
            linear ? (ctx.device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)
                          ? RHI::PixelFormat::RGBA16F
                          : RHI::PixelFormat::RGBA8_SRGB)
                   : RHI::PixelFormat::RGBA8;
        // Occluder mask: резолвим stencil-метки scene-прохода в R8 (FBO делит
        // stencil RB scene-RT). Безусловно когда post активен (один дешёвый R8-
        // квад) - помеченный кастом-меш учитывается без Scene round-trip'а; ноль
        // окклюдеров → маска вся 0 → эффект везде (дефолт). nullptr при сбое RT
        // → Execute трактует как "маски нет".
        auto maskTex = ctx.postFxMask->ProduceMask(host->SceneRT()->Handle(), W, H);
        FIRE2D_PROFILE_SCOPE("Post-processing");
        Graphics::PostEffect* builtins[] = { ctx.fog };
        finalFrame = ctx.postStack->Execute(host->SceneRT()->AsTexture(), W, H, workFmt,
                                            /*sceneIsLinear=*/linear, volumes, maskTex, builtins);
    } else {
        finalFrame = { host->SceneRT()->AsTexture(), /*isLinear=*/linear };
    }

    // Блики в объективе (LensFlare): после пост-обработки (туман на блик не
    // ложится - он в объективе), до bloom (яркое ядро даёт ореол).
    if (ctx.lensFlare && mainCam) {
        FIRE2D_PROFILE_SCOPE("Lens flares");
        std::vector<Graphics::LensFlareInstance> flares;
        for (LensFlare* f : scene->FindComponentsOfType<LensFlare>())
            if (auto inst = f->BuildInstance(*mainCam)) flares.push_back(*inst);
        if (!flares.empty())
            if (auto tex = ctx.lensFlare->Render(finalFrame.texture, W, H, *mainCam, flares))
                finalFrame.texture = tex;
    }

    // Финальная обработка экранной камеры (override'ы Bloom / ColorAdjustments /
    // Tonemapping её объёмов): ореол и LUT цветокоррекции - здесь, применяет их
    // финальный проход FinalPost (ApplyFinalGrading). Linear-кадр.
    if (linear && mainCam) {
        finalFrame.volumes = &volumes;
        const auto& bloom = volumes.Get<Graphics::Bloom>();
        if (bloom.IsActive() && ctx.bloom)
        {
            FIRE2D_PROFILE_SCOPE("Bloom");
            finalFrame.bloom = ctx.bloom->Render(finalFrame.texture, W, H, bloom.Settings());
        }
        if (ctx.gradingLut && Graphics::IsColorGradingActive(volumes)) {
            FIRE2D_PROFILE_SCOPE("Color grading LUT");
            finalFrame.lut = ctx.gradingLut->Render(volumes);
        }
    }

    ctx.device->BindRenderTarget(nullptr);
    ctx.device->SetViewport(screenVp);
    {
        FIRE2D_PROFILE_SCOPE("Frame output");
        host->PresentFrame(finalFrame);
    }
    host->ServicePendingCapture();   // FBO 0 несёт презентованный кадр (с post-fx/OETF)
}

} // namespace Fire2D::Render
