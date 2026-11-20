#include "D3D12CpuDescriptors.h"

namespace Fire2D::RHI::D3D12 {

void CpuDescriptors::Init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type) {
    m_Device    = device;
    m_Type      = type;
    m_Increment = device->GetDescriptorHandleIncrementSize(type);
}

D3D12_CPU_DESCRIPTOR_HANDLE CpuDescriptors::Allocate() {
    if (m_Free.empty()) {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type           = m_Type;
        desc.NumDescriptors = kPageSize;
        desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        ComPtr<ID3D12DescriptorHeap> page;
        if (FAILED(m_Device->CreateDescriptorHeap(&desc, __uuidof(ID3D12DescriptorHeap),
                                                  reinterpret_cast<void**>(page.Put()))))
            return D3D12_CPU_DESCRIPTOR_HANDLE{ 0 };
        const D3D12_CPU_DESCRIPTOR_HANDLE base = page->GetCPUDescriptorHandleForHeapStart();
        for (uint32_t i = kPageSize; i-- > 0;)
            m_Free.push_back({ base.ptr + std::size_t(i) * m_Increment });
        m_Pages.push_back(std::move(page));
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE h = m_Free.back();
    m_Free.pop_back();
    return h;
}

void CpuDescriptors::Free(D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    if (handle.ptr) m_Free.push_back(handle);
}

} // namespace Fire2D::RHI::D3D12
