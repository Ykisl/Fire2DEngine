#pragma once
#include <functional>

#include <cstdint>

// Fire2D::Render - render-orchestration слой. Стоит ВЫШЕ Graphics и Scene в
// include-DAG: оркестратор оперирует Scene&/Camera (Scene -> Graphics строго
// one-way), поэтому НЕ может жить в Graphics::. Application делегирует сюда весь
// рендер кадра и отвечает за swap после возврата из RenderHost::Render.

namespace Fire2D { class Scene; }
namespace Fire2D::RHI { class IRenderDevice; }
namespace Fire2D::Graphics {
    class PostProcessStack;
    class PostFxMask;
    class SceneColorGrab;
    class DepthGrab;
    class BloomRenderer;
    class ColorGradingLutRenderer;
    class LensFlareRenderer;
    class AmbientOcclusionRenderer;
    class VolumetricFogRenderer;
}
namespace Fire2D::Render { class ShadowPass; class DepthNormalsPass; }

namespace Fire2D::Render {

class IRenderHost;

// Pipeline заимствует ресурсы на один кадр. Проходы и кэш RT принадлежат
// RenderHost и переживают смену сцены. Устройство и сцену хранит Application.
struct RenderFrameContext {
    RHI::IRenderDevice*          device         = nullptr;  // m_Device
    Scene*                       scene          = nullptr;  // m_Scene (данные + Render()-примитив)
    uint32_t                     screenW        = 0;        // graphics output width
    uint32_t                     screenH        = 0;        // graphics output height
    // Фиксированное внутреннее разрешение сцены (Application::SetRenderResolution);
    // 0 x 0 = сцена в разрешении экрана. Present масштабирует его сам (host).
    uint32_t                     renderW        = 0;
    uint32_t                     renderH        = 0;
    Graphics::PostProcessStack*  postStack      = nullptr;  // &m_PostStack
    Graphics::PostFxMask*        postFxMask     = nullptr;  // &m_PostFxMask
    Graphics::SceneColorGrab*    sceneColorGrab = nullptr;  // &m_SceneColorGrab
    Graphics::DepthGrab*         depthGrab      = nullptr;  // &m_DepthGrab (_CameraDepthTexture)
    ShadowPass*                  shadowPass     = nullptr;  // &m_ShadowPass (карта теней кадра)
    Graphics::BloomRenderer*     bloom          = nullptr;  // &m_Bloom (ореол HDR-кадра)
    Graphics::ColorGradingLutRenderer* gradingLut = nullptr; // &m_GradingLut (LUT цветокоррекции)
    Graphics::VolumetricFogRenderer* fog        = nullptr;  // &m_Fog (туман объёмов, первым в пост-обработке)
    Graphics::LensFlareRenderer* lensFlare      = nullptr;  // &m_LensFlare (блики в объективе)
    DepthNormalsPass*            depthNormals   = nullptr;  // &m_DepthNormals (глубина+нормали для AO)
    Graphics::AmbientOcclusionRenderer* ambientOcclusion = nullptr;  // &m_AmbientOcclusion (GTAO)
    IRenderHost*                 host           = nullptr;  // platform-хуки (present/overlay/capture/sceneRT)
    bool offscreen = false;
    std::function<void()> beforeWorld;
};

} // namespace Fire2D::Render
