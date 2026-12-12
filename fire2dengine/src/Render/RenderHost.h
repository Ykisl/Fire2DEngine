#pragma once

#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"
#include "Fire2D/Graphics/PostProcess/BloomRenderer.h"
#include "Fire2D/Graphics/PostProcess/ColorGradingLutRenderer.h"
#include "Fire2D/Graphics/LensFlareRenderer.h"
#include "Fire2D/Graphics/PostProcess/PostFxMask.h"
#include "Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h"
#include "Fire2D/Graphics/SceneColorGrab.h"
#include "Fire2D/Graphics/DepthGrab.h"
#include "Fire2D/Render/DepthNormalsPass.h"
#include "Fire2D/Render/ShadowPass.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Graphics/ReadbackResult.h"
#include "Fire2D/Render/IRenderHost.h"
#include "Fire2D/Render/RenderPipeline.h"
#include "Fire2D/Render/RenderResolution.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Platform/GraphicsOutput.h"

#include <functional>
#include <memory>
#include <utility>

namespace Fire2D::Graphics { class Mesh; class Material; }

namespace Fire2D::Render {

// Живёт между сменами сцен. Device и output принадлежат Application.
// Настройки и запрос capture доступны ещё до создания окна.
class RenderHost final : public IRenderHost {
public:
    explicit RenderHost(std::function<void()> overlay);
    ~RenderHost() override;

    void Render(Scene& scene, RHI::IRenderDevice& device, IGraphicsOutput& output);
    Graphics::PostProcessStack& PostProcess() { return m_PostStack; }
    void SetRenderResolution(RenderResolution value) { m_RenderResolution = value; }
    const RenderResolution& GetRenderResolution() const { return m_RenderResolution; }
    RHI::Viewport PresentViewport() const { return m_PresentViewport; }
    void CaptureBackbuffer(std::function<void(const Graphics::PixelReadback&)> onCaptured) {
        m_PendingCapture = std::move(onCaptured);
    }

private:
    friend class CameraOutput;
    RenderFrameContext Context(Scene& scene, RHI::IRenderDevice& device);
    Graphics::RenderTexture* m_Destination = nullptr;
    bool m_Written = false;
    bool EnsureSceneRT(uint32_t w, uint32_t h,
                       RHI::PixelFormat fmt, bool hasStencil, uint32_t samples) override;
    Graphics::RenderTexture* SceneRT()    const override { return m_SceneRT.get(); }
    RHI::PixelFormat         SceneRTFmt() const override { return m_SceneRTFmt; }
    void PresentFrame(const Graphics::PostProcessResult& result) override;
    void DrawOverlay() override { if (m_Overlay) m_Overlay(); }
    void ServicePendingCapture() override;

    RHI::IRenderDevice* m_Device = nullptr;
    IGraphicsOutput* m_GraphicsOutput = nullptr;
    std::function<void()> m_Overlay;
    std::function<void(const Graphics::PixelReadback&)> m_PendingCapture; // CaptureBackbuffer one-shot
    RenderPipeline m_Pipeline;

    std::shared_ptr<Graphics::RenderTexture> m_SceneRT;
    RHI::PixelFormat                         m_SceneRTFmt = RHI::PixelFormat::RGBA8_SRGB;
    bool                                     m_SceneRTHasStencil = false;  // часть cache-ключа
    uint32_t                                 m_RequestedSamples = 1;
    bool                                     m_SceneRTNearest = false;     // часть cache-ключа
    RenderResolution                         m_RenderResolution;
    RHI::Viewport                            m_PresentViewport;            // последний present-rect
    std::shared_ptr<Graphics::Material>      m_PresentMat;
    std::unique_ptr<Graphics::Mesh>          m_PresentMesh;

    // Стек post-эффектов очищается приложением при смене сцены.
    Graphics::PostProcessStack               m_PostStack;
    // Производитель post-fx occluder mask (R8 из stencil-меток scene-RT).
    // Инвалидируется при пересоздании scene-RT (держит заимствованный RB).
    Graphics::PostFxMask                     m_PostFxMask;
    // Snapshot opaque-цвета (refraction / _SceneColor). Pooled RT, инвалидируется
    // при пересоздании scene-RT (resize/формат).
    Graphics::SceneColorGrab                 m_SceneColorGrab;
    // Snapshot opaque-depth (_CameraDepthTexture). Pooled depth-texture RT,
    // инвалидируется при пересоздании scene-RT.
    Graphics::DepthGrab                      m_DepthGrab;
    // Карта теней кадра (атлас каскадов направленного света), до камер.
    ShadowPass                               m_ShadowPass;
    // Ореол HDR-кадра (override Bloom объёмов камеры) - цепочка RT.
    Graphics::BloomRenderer                  m_Bloom;
    // LUT цветокоррекции (override'ы ColorAdjustments / Tonemapping) для FinalPost.
    Graphics::ColorGradingLutRenderer        m_GradingLut;
    // Объёмный туман (override VolumetricFog) - первым эффектом пост-обработки.
    Graphics::VolumetricFogRenderer          m_Fog;
    // Блики в объективе (компоненты LensFlare) - после пост-обработки, до bloom.
    Graphics::LensFlareRenderer              m_LensFlare;
    // Экранный AO (override AmbientOcclusion): глубина+нормали до opaque и GTAO.
    DepthNormalsPass                         m_DepthNormals;
    Graphics::AmbientOcclusionRenderer       m_AmbientOcclusion;
};

} // namespace Fire2D::Render
