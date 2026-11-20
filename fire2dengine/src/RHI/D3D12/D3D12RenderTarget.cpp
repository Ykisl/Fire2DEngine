#include "D3D12RenderTarget.h"
#include "D3D12Device.h"

namespace Fire2D::RHI::D3D12 {

D3D12RenderTarget::D3D12RenderTarget(D3D12Device& device, uint32_t width, uint32_t height, uint32_t samples)
    : m_Device(device), m_Width(width), m_Height(height), m_Samples(samples) {}

D3D12RenderTarget::~D3D12RenderTarget() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    m_Device.ForgetRenderTarget(this);
    if (m_Rtv.ptr) m_Device.RtvDescriptors().Free(m_Rtv);
    if (m_Dsv.ptr) m_Device.DsvDescriptors().Free(m_Dsv);
    if (m_MsaaColor.resource)     m_Device.DeferRelease(ComPtr<IUnknown>(m_MsaaColor.resource.Get()));
    if (m_DepthResource.resource) m_Device.DeferRelease(ComPtr<IUnknown>(m_DepthResource.resource.Get()));
}

TrackedResource* D3D12RenderTarget::ColorTarget() {
    if (m_Samples > 1 && m_MsaaColor.resource) return &m_MsaaColor;
    return m_Color ? &m_Color->Resource() : nullptr;
}

TrackedResource* D3D12RenderTarget::DepthTarget() {
    if (m_DepthTexture)           return &m_DepthTexture->Resource();
    if (m_DepthResource.resource) return &m_DepthResource;
    if (m_SharedDepth)            return m_SharedDepth->DepthTarget();
    return nullptr;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12RenderTarget::DepthView() const {
    if (m_DepthTexture || m_DepthResource.resource) return m_Dsv;
    if (m_SharedDepth)                              return m_SharedDepth->DepthView();
    return D3D12_CPU_DESCRIPTOR_HANDLE{ 0 };
}

} // namespace Fire2D::RHI::D3D12
