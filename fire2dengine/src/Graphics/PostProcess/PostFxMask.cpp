#include "Fire2D/Graphics/PostProcess/PostFxMask.h"

#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/RHI/ClearFlags.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D::Graphics {

PostFxMask::PostFxMask()  = default;
PostFxMask::~PostFxMask() = default;

void PostFxMask::Invalidate() {
    m_MaskRT.reset();
    m_MaskW = 0;
    m_MaskH = 0;
    m_SrcRT = nullptr;
}

void PostFxMask::EnsureResources() {
    if (!m_ResolveMat) {
        if (auto sh = BuiltinShaders::MaskResolve()) {
            m_ResolveMat = std::make_shared<Material>(sh);
        }
    }
    if (!m_Quad) {
        // Fullscreen NDC quad ([-1,1]) - как PostBlitter. UV не используется
        // (резолв пишет константу), но layout должен совпасть с MaskResolve VS.
        m_Quad = Primitives::Quad(Math::Rect{ -1.0f, -1.0f, 2.0f, 2.0f },
                                  Fire2D::Color::White());
    }
}

std::shared_ptr<Texture> PostFxMask::ProduceMask(RHI::IRenderTarget* sceneRT,
                                                 uint32_t w, uint32_t h) {
    if (!sceneRT || w == 0 || h == 0) return nullptr;
    auto* device = CurrentDevice();
    if (!device) return nullptr;

    EnsureResources();
    if (!m_ResolveMat || !m_Quad) return nullptr;

    // (Пере)создать borrowed-RB mask-RT при смене размера / идентичности scene-RT.
    if (!m_MaskRT || m_MaskW != w || m_MaskH != h || m_SrcRT != sceneRT) {
        Invalidate();
        RHI::RenderTargetDesc desc{};
        desc.width       = w;
        desc.height      = h;
        desc.colorFormat = RHI::PixelFormat::R8;            // 1-канальная маска
        desc.filter      = RHI::TextureFilter::Nearest;     // бинарная - без интерполяции границы
        desc.wrap        = RHI::TextureWrap::ClampToEdge;
        desc.debugName   = "PostFxMaskRT";
        auto target = device->CreateRenderTargetSharingDepthStencil(desc, sceneRT);
        if (!target) {
            if (!m_WarnedFail) {
                FIRE2D_WARN("PostFxMask: shared-depth-stencil RT недоступен - "
                            "маска не формируется (post применяется везде)");
                m_WarnedFail = true;
            }
            return nullptr;
        }
        m_WarnedFail = false;
        m_MaskRT = RenderTexture::Adopt(std::move(target), w, h);
        if (!m_MaskRT) return nullptr;
        m_MaskW = w;
        m_MaskH = h;
        m_SrcRT = sceneRT;
    }

    // Резолв. ВАЖНО: чистим ТОЛЬКО color - depth/stencil RB общий со scene-RT,
    // ClearFlag_Stencil стёр бы метки сцены до того как резолв их прочитает.
    device->BindRenderTarget(m_MaskRT->Handle());        // auto-viewport = mask size
    device->SetClearColor(Fire2D::Color{ 0.0f, 0.0f, 0.0f, 0.0f });
    device->SetStencilState(StencilDisabled());          // чтобы color-clear не маскировался
    device->Clear(RHI::ClearFlag_Color);

    // Рисуем вручную (не Mesh::Draw): нужно поставить stencil-TEST override ПОСЛЕ
    // ApplyPass (BindPipeline бейкает stencil=off) и ДО draw'а - Mesh::Draw
    // повторно вызвал бы ApplyPass и затёр бы override.
    m_ResolveMat->Apply();                                // BindPipeline + UBO
    device->SetStencilState(OccluderStencilTest());       // Equal, ref=1, readMask=0x01, no write
    device->BindVertexBuffer(m_Quad->VertexBuffer());
    if (m_Quad->IsIndexed()) {
        device->BindIndexBuffer(m_Quad->IndexBuffer(), m_Quad->IndexFormat());
        device->DrawIndexed(m_Quad->IndexCount());
    } else {
        device->Draw(m_Quad->VertexCount());
    }
    device->SetStencilState(StencilDisabled());           // сброс override

    m_MaskRT->Resolve();                                  // no-op (non-MSAA)
    return m_MaskRT->AsTexture();
}

} // namespace Fire2D::Graphics
