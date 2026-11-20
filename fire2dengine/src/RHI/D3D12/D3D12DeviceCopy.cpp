// D3D12Device: резолв MSAA, копирование цвета/глубины между таргетами,
// readback (отправляет список команд и ждёт GPU, как glReadPixels).

#include "D3D12Device.h"
#include "D3D12Formats.h"
#include "D3D12RenderTarget.h"
#include "D3D12Texture.h"

#include "Fire2D/Core/Log.h"

#include <cstring>

namespace Fire2D::RHI::D3D12 {

void D3D12Device::ResolveRenderTarget(IRenderTarget* target) {
    auto* rt = static_cast<D3D12RenderTarget*>(target);
    if (!rt || rt->SampleCount() <= 1 || !rt->m_MsaaColor.resource || !rt->m_Color || m_DeviceLost) return;
    Transition(rt->m_MsaaColor, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
    Transition(rt->m_Color->Resource(), D3D12_RESOURCE_STATE_RESOLVE_DEST);
    m_List->ResolveSubresource(rt->m_Color->Resource().resource.Get(), 0, rt->m_MsaaColor.resource.Get(), 0,
                               rt->m_ColorFormat);
}

void D3D12Device::BlitColor(IRenderTarget* srcTarget, IRenderTarget* dstTarget) {
    auto* src = static_cast<D3D12RenderTarget*>(srcTarget);
    auto* dst = static_cast<D3D12RenderTarget*>(dstTarget);
    if (!src || !dst || !src->ColorTarget() || !dst->m_Color || m_DeviceLost) return;
    if (src->Width() != dst->Width() || src->Height() != dst->Height() || dst->SampleCount() != 1) {
        static bool warned = false;
        if (!warned) { warned = true; FIRE2D_WARN("D3D12: BlitColor with scaling / MSAA destination is not supported yet"); }
        return;
    }
    TrackedResource& to = dst->m_Color->Resource();
    if (src->SampleCount() > 1) {
        Transition(src->m_MsaaColor, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
        Transition(to, D3D12_RESOURCE_STATE_RESOLVE_DEST);
        m_List->ResolveSubresource(to.resource.Get(), 0, src->m_MsaaColor.resource.Get(), 0, dst->m_ColorFormat);
        return;
    }
    TrackedResource& from = src->m_Color->Resource();
    Transition(from, D3D12_RESOURCE_STATE_COPY_SOURCE);
    Transition(to, D3D12_RESOURCE_STATE_COPY_DEST);
    m_List->CopyResource(to.resource.Get(), from.resource.Get());
}

void D3D12Device::BlitDepth(IRenderTarget* srcTarget, IRenderTarget* dstTarget) {
    auto* src = static_cast<D3D12RenderTarget*>(srcTarget);
    auto* dst = static_cast<D3D12RenderTarget*>(dstTarget);
    if (!src || !dst || m_DeviceLost) return;
    TrackedResource* from = src->DepthTarget();
    TrackedResource* to   = dst->DepthTarget();
    // Как glBlitFramebuffer(DEPTH): только одинаковый размер, без MSAA.
    if (!from || !to || src->Width() != dst->Width() || src->Height() != dst->Height() ||
        src->SampleCount() != 1 || dst->SampleCount() != 1)
        return;
    Transition(*from, D3D12_RESOURCE_STATE_COPY_SOURCE);
    Transition(*to, D3D12_RESOURCE_STATE_COPY_DEST);
    m_List->CopyResource(to->resource.Get(), from->resource.Get());
}

bool D3D12Device::ReadTexture(TrackedResource& src, PixelFormat format, uint32_t texW, uint32_t texH,
                              uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out) {
    if (!src.resource || !out || w == 0 || h == 0 || x + w > texW || y + h > texH || m_DeviceLost) return false;
    if (format == PixelFormat::RGBA16F || format == PixelFormat::RGBA32F || format == PixelFormat::Depth24Stencil8)
        return false;   // как в GL-бэкенде: RGBA8-readback только для 8-битных форматов
    const uint32_t bpp   = ResourceBytesPerPixel(format);
    const uint32_t pitch = (w * bpp + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = uint64_t(pitch) * h; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> readback;
    if (FAILED(m_Device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr, __uuidof(ID3D12Resource),
                                                 reinterpret_cast<void**>(readback.Put()))))
        return false;

    // RHI: прямоугольник от левого нижнего угла (как glReadPixels); строки в
    // ресурсе - сверху вниз.
    const uint32_t top = texH - (y + h);
    const D3D12_RESOURCE_STATES prev = src.state;
    Transition(src, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource        = src.resource.Get();
    from.Type             = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION to{};
    to.pResource                          = readback.Get();
    to.Type                               = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint.Format   = ResourceFormat(format);
    to.PlacedFootprint.Footprint.Width    = w;
    to.PlacedFootprint.Footprint.Height   = h;
    to.PlacedFootprint.Footprint.Depth    = 1;
    to.PlacedFootprint.Footprint.RowPitch = pitch;
    const D3D12_BOX box{ x, top, 0, x + w, top + h, 1 };
    m_List->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
    Transition(src, prev);

    Submit();
    WaitIdle();
    ReopenList();

    void* mapped = nullptr;
    const D3D12_RANGE range{ 0, SIZE_T(pitch) * h };
    if (FAILED(readback->Map(0, &range, &mapped))) return false;
    auto* dst = static_cast<uint8_t*>(out);
    for (uint32_t row = 0; row < h; ++row) {
        const uint8_t* s = static_cast<const uint8_t*>(mapped) + std::size_t(row) * pitch;
        uint8_t*       d = dst + std::size_t(row) * w * 4;
        for (uint32_t i = 0; i < w; ++i) {
            switch (bpp) {
                case 1:  d[i*4] = s[i];       d[i*4+1] = 0;          d[i*4+2] = 0;          d[i*4+3] = 255;        break;
                case 2:  d[i*4] = s[i*2];     d[i*4+1] = s[i*2+1];   d[i*4+2] = 0;          d[i*4+3] = 255;        break;
                default: d[i*4] = s[i*4];     d[i*4+1] = s[i*4+1];   d[i*4+2] = s[i*4+2];   d[i*4+3] = s[i*4+3];   break;
            }
        }
    }
    const D3D12_RANGE noWrite{ 0, 0 };
    readback->Unmap(0, &noWrite);
    return true;
}

bool D3D12Device::ReadPixelsFromTarget(IRenderTarget* target, uint32_t x, uint32_t y,
                                       uint32_t w, uint32_t h, void* out) {
    auto* rt = static_cast<D3D12RenderTarget*>(target);
    if (!rt || !rt->m_Color) return false;
    // MSAA: читается резолв-текстура (вызывающий делал ResolveRenderTarget).
    return ReadTexture(rt->m_Color->Resource(), rt->m_Color->Format(), rt->Width(), rt->Height(), x, y, w, h, out);
}

void D3D12Device::ReadPixelsRGBA8(uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out) {
    if (m_TargetDirty) ResolveTarget();
    if (m_RenderTarget) { ReadPixelsFromTarget(m_RenderTarget, x, y, w, h, out); return; }
    if (m_Target.color)
        ReadTexture(*m_Target.color, PixelFormat::RGBA8, m_BackWidth, m_BackHeight, x, y, w, h, out);
}

} // namespace Fire2D::RHI::D3D12
