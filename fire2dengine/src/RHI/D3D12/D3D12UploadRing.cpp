#include "D3D12UploadRing.h"

namespace Fire2D::RHI::D3D12 {

bool UploadRing::NewPage(uint64_t size, Page& out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension        = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width            = size;
    desc.Height           = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels        = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout           = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(m_Device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 __uuidof(ID3D12Resource),
                                                 reinterpret_cast<void**>(out.resource.Put()))))
        return false;
    D3D12_RANGE noRead{ 0, 0 };
    void* mapped = nullptr;
    if (FAILED(out.resource->Map(0, &noRead, &mapped))) return false;
    out.cpu  = static_cast<uint8_t*>(mapped);
    out.gpu  = out.resource->GetGPUVirtualAddress();
    out.size = size;
    out.used = 0;
    return true;
}

void UploadRing::BeginFrame(uint32_t frameIndex) {
    m_Frame = frameIndex;
    for (Page& p : m_InUse[frameIndex]) {
        if (p.size == kPageSize) { p.used = 0; m_Spare.push_back(std::move(p)); }
        // крупные одноразовые страницы просто отпускаются
    }
    m_InUse[frameIndex].clear();
}

UploadAllocation UploadRing::Allocate(uint64_t size, uint64_t align) {
    std::vector<Page>& pages = m_InUse[m_Frame];
    if (!pages.empty()) {
        Page& p = pages.back();
        const uint64_t offset = (p.used + align - 1) & ~(align - 1);
        if (offset + size <= p.size) {
            p.used = offset + size;
            return { p.cpu + offset, p.gpu + offset, p.resource.Get(), offset };
        }
    }
    Page page;
    if (size > kPageSize) {
        if (!NewPage((size + 0xFFFF) & ~0xFFFFull, page)) return {};
    } else if (!m_Spare.empty()) {
        page = std::move(m_Spare.back());
        m_Spare.pop_back();
    } else if (!NewPage(kPageSize, page)) {
        return {};
    }
    page.used = size;
    pages.push_back(std::move(page));
    Page& p = pages.back();
    return { p.cpu, p.gpu, p.resource.Get(), 0 };
}

} // namespace Fire2D::RHI::D3D12
