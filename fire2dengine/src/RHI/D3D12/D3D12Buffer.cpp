#include "D3D12Buffer.h"
#include "D3D12Device.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::RHI::D3D12 {

namespace {
constexpr D3D12_RESOURCE_STATES kShaderRead =
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
} // namespace

D3D12Buffer::D3D12Buffer(D3D12Device& device, const BufferDesc& desc)
    : m_Device(device), m_Usage(desc.usage), m_Size(desc.size), m_Stride(desc.stride),
      m_Dynamic(desc.usage == BufferUsage::Uniform ||
                (desc.usage != BufferUsage::Storage && desc.access != BufferAccess::Static)) {
    if (m_Dynamic) {
        m_Shadow.assign(m_Size, 0);
        if (desc.initialData) {
            std::memcpy(m_Shadow.data(), desc.initialData, m_Size);
            m_Extent = m_Size;
        }
        return;
    }
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension        = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width            = std::max<size_t>(m_Size, 4);
    rd.Height           = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels        = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout           = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device.Native()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd,
                                                        D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                        __uuidof(ID3D12Resource),
                                                        reinterpret_cast<void**>(m_Static.resource.Put())))) {
        FIRE2D_ERROR("D3D12: buffer creation failed (" + std::to_string(m_Size) + " bytes)");
        return;
    }
    m_Static.state = D3D12_RESOURCE_STATE_COMMON;
    switch (m_Usage) {
        case BufferUsage::Index:   m_ReadState = D3D12_RESOURCE_STATE_INDEX_BUFFER |
                                                 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; break;
        case BufferUsage::Storage: m_ReadState = kShaderRead; break;
        default:                   m_ReadState = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER |
                                                 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; break;
    }
    if (desc.initialData) UploadStatic(desc.initialData, m_Size, 0);
    else                  m_Device.Transition(m_Static, m_ReadState);
}

D3D12Buffer::~D3D12Buffer() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    m_Device.ForgetBuffer(this);
    if (m_Static.resource) m_Device.DeferRelease(ComPtr<IUnknown>(m_Static.resource.Get()));
}

void D3D12Buffer::Update(const void* data, size_t size, size_t offset) {
    if (!data || size == 0 || offset + size > m_Size) return;
    if (m_Dynamic) {
        std::memcpy(m_Shadow.data() + offset, data, size);
        m_Extent = std::max(m_Extent, offset + size);
        m_Dirty  = true;
        return;
    }
    UploadStatic(data, size, offset);
}

void D3D12Buffer::UploadStatic(const void* data, size_t size, size_t offset) {
    if (!m_Static.resource) return;
    const UploadAllocation a = m_Device.Upload(size, 16);
    if (!a.cpu) return;
    std::memcpy(a.cpu, data, size);
    m_Device.Transition(m_Static, D3D12_RESOURCE_STATE_COPY_DEST);
    m_Device.List()->CopyBufferRegion(m_Static.resource.Get(), offset, a.resource, a.offset, size);
    m_Device.Transition(m_Static, m_ReadState);
}

D3D12_GPU_VIRTUAL_ADDRESS D3D12Buffer::Address() {
    if (!m_Dynamic) return m_Static.resource ? m_Static.resource->GetGPUVirtualAddress() : 0;
    if (m_Dirty || m_Serial != m_Device.FrameSerial() || !m_Address) {
        // Константы: срез на весь cbuffer (шейдер читает его целиком) с выравниванием 256.
        const bool   uniform = m_Usage == BufferUsage::Uniform;
        const size_t copy    = uniform ? m_Size : std::max<size_t>(m_Extent, 16);
        const size_t alloc   = uniform ? (m_Size + 255) & ~size_t(255) : copy;
        const UploadAllocation a = m_Device.Upload(alloc, uniform ? 256 : 16);
        if (!a.cpu) return 0;
        std::memcpy(a.cpu, m_Shadow.data(), std::min(copy, m_Shadow.size()));
        m_Address      = a.gpu;
        m_RingResource = a.resource;
        m_RingOffset   = a.offset;
        m_Serial  = m_Device.FrameSerial();
        m_Dirty   = false;
    }
    return m_Address;
}

uint32_t D3D12Buffer::ViewSize() const {
    return uint32_t(m_Dynamic ? std::max<size_t>(m_Extent, 16) : m_Size);
}

bool D3D12Buffer::WriteSrv(D3D12_CPU_DESCRIPTOR_HANDLE dest, bool raw) {
    ID3D12Resource* resource = nullptr;
    uint64_t        offset   = 0;
    if (m_Dynamic) {
        if (!Address()) return false;
        resource = m_RingResource;
        offset   = m_RingOffset;
    } else {
        resource = m_Static.resource.Get();
    }
    const uint32_t bytes = ViewSize();
    if (!resource || bytes < 4) return false;
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.ViewDimension           = D3D12_SRV_DIMENSION_BUFFER;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (!raw && m_Stride > 0 && offset % m_Stride == 0) {
        sd.Format                     = DXGI_FORMAT_UNKNOWN;
        sd.Buffer.FirstElement        = offset / m_Stride;
        sd.Buffer.NumElements         = bytes / m_Stride;
        sd.Buffer.StructureByteStride = m_Stride;
    } else {
        sd.Format              = DXGI_FORMAT_R32_TYPELESS;
        sd.Buffer.FirstElement = offset / 4;
        sd.Buffer.NumElements  = bytes / 4;
        sd.Buffer.Flags        = D3D12_BUFFER_SRV_FLAG_RAW;
    }
    if (sd.Buffer.NumElements == 0) return false;
    m_Device.Native()->CreateShaderResourceView(resource, &sd, dest);
    return true;
}

} // namespace Fire2D::RHI::D3D12
