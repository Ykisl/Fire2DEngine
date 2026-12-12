#pragma once
#include "Fire2D/Render/SkyboxPass.h"

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Render/RenderFrameContext.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Volume/VolumeStack.h"

#include <cstdint>

namespace Fire2D::Graphics { class RenderTexture; class BaseCamera; }

namespace Fire2D::Render {

// Render-координатор (Unity RenderPipeline.Render(cameras[]) модель). Владеет ВСЕЙ
// оркестрацией кадра, вынесенной из Application: перечисление+порядок камер,
// per-camera target-select, offscreen-first target-камеры, offscreen-RT-vs-
// backbuffer решение, post-fx + present + OETF sequencing, MainCamera save/restore,
// scene-color-grab wiring. Одалживает GPU-ресурсы через RenderFrameContext; зовёт
// Scene::Render() (НЕТРОНУТЫЙ per-camera примитив) - НЕ переписывает leaf-draw.
// Stateless между кадрами кроме single-level target-render guard.
class FIRE2D_EXPORT RenderPipeline {
public:
    // Один полный кадр. Возвращает с bound FBO 0 (для последующего SwapBuffers /
    // capture, которые делает caller). ServicePendingCapture фаерится через host
    // ДО возврата (перед swap'ом в Application).
    void Render(const RenderFrameContext& ctx);
    void RenderView(const RenderFrameContext& ctx);

private:
    SkyboxPass m_SkyboxPass;
    // Target-камеры (Camera.targetTexture) -> их RT, в порядке перечисления,
    // MainCamera save/restore. Было Application::RenderCameraTargets.
    // Карта теней кадра (Render::ShadowPass) - до всех камер.
    void RenderShadows(const RenderFrameContext& ctx);
    void RenderTargetCameras(const RenderFrameContext& ctx);
    // Экранная камера: legacy fast-path ЛИБО sceneRT -> post -> present. Было
    // screen-branch'ем Application::RenderOnly. Два clear-блока inline (НЕ merge).
    void RenderScreenCamera(const RenderFrameContext& ctx);

    // Apply the camera clear mode and optional background.
    // Единственная точка истины - зовётся и RenderScreenCamera, и
    // RenderTargetCameras.
    //   resolvedBg     - фон УЖЕ приведён к цвет-пространству caller'ом (linear
    //                    ToRender vs gamma); helper остаётся ColorPipeline-agnostic.
    //   extraClearBits - биты, форсируемые независимо от clearFlags (ClearFlag_
    //                    Stencil для сброса occluder-маски на post-fx screen-пути).
    //   forceDepthClear- screen-путь передаёт true: движковый sceneRT/backbuffer
    //                    ОБЯЗАН чистить depth (Nothing не должен воскресить 9e6600f).
    // SetStencilState(StencilDisabled()) caller выставляет сам, когда extraClearBits
    // несёт stencil (helper GL-state не трогает).
    void ApplyCameraClear(const RenderFrameContext&    ctx,
                          const Graphics::BaseCamera*   cam,
                          const Fire2D::Color&          resolvedBg,
                          std::uint32_t                 extraClearBits,
                          bool                          forceDepthClear, bool hdr = false);

    Graphics::RenderTexture* m_RenderingTarget = nullptr;  // single-level guard
    // Объёмы кадра без экранной камеры: значения по умолчанию (ничего не включено).
    Graphics::VolumeStack    m_NoVolumes;
};

} // namespace Fire2D::Render
