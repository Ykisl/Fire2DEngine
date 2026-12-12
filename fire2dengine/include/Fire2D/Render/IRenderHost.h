#pragma once

#include "Fire2D/RHI/TextureTypes.h"   // RHI::PixelFormat

#include <cstdint>

namespace Fire2D::Graphics { class RenderTexture; struct PostProcessResult; }

namespace Fire2D::Render {

// Platform/resource-хуки, которые pipeline'у НУЖНЫ, но он ими не владеет.
// RenderHost владеет ресурсами и передаёт себя через RenderFrameContext.
// В тестах pipeline можно запустить с отдельной реализацией интерфейса.
class IRenderHost {
public:
    virtual ~IRenderHost() = default;

    // Создать/переиспользовать scene-RT по размеру, формату, stencil и фильтру.
    // false при неудаче аллокации.
    virtual bool EnsureSceneRT(uint32_t w, uint32_t h,
                               RHI::PixelFormat fmt, bool hasStencil, uint32_t samples = 1) = 0;
    virtual Graphics::RenderTexture* SceneRT()    const = 0;  // текущий m_SceneRT (после Ensure)
    virtual RHI::PixelFormat         SceneRTFmt() const = 0;  // текущий m_SceneRTFmt

    // Present финальной текстуры в backbuffer (OETF из result.isLinear).
    virtual void PresentFrame(const Graphics::PostProcessResult& result) = 0;
    // Инфраструктурный оверлей (Application::OnRender) - рисуется в bound target.
    virtual void DrawOverlay() = 0;
    // One-shot backbuffer-capture (CaptureBackbuffer) - фаерится РОВНО перед swap.
    virtual void ServicePendingCapture() = 0;
};

} // namespace Fire2D::Render
