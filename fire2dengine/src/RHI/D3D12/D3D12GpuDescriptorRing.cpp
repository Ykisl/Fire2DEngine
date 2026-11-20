#include "D3D12GpuDescriptorRing.h"

namespace Fire2D::RHI::D3D12 {

bool GpuDescriptorRing::Init(ID3D12Device* device, uint32_t perFrame) {
    D3D12_DESCRIPTOR_HEAP_DESC desc{};
    desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    desc.NumDescriptors = perFrame * kFramesInFlight;
    desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(device->CreateDescriptorHeap(&desc, __uuidof(ID3D12DescriptorHeap),
                                            reinterpret_cast<void**>(m_Heap.Put()))))
        return false;
    m_Increment = device->GetDescriptorHandleIncrementSize(desc.Type);
    m_PerFrame  = perFrame;
    return true;
}

void GpuDescriptorRing::BeginFrame(uint32_t frameIndex) {
    m_Begin = frameIndex * m_PerFrame;
    m_Used  = 0;
}

bool GpuDescriptorRing::Allocate(uint32_t count, D3D12_CPU_DESCRIPTOR_HANDLE& cpu,
                                 D3D12_GPU_DESCRIPTOR_HANDLE& gpu) {
    if (m_Used + count > m_PerFrame) return false;
    const uint64_t index = uint64_t(m_Begin) + m_Used;
    cpu.ptr = m_Heap->GetCPUDescriptorHandleForHeapStart().ptr + std::size_t(index * m_Increment);
    gpu.ptr = m_Heap->GetGPUDescriptorHandleForHeapStart().ptr + index * m_Increment;
    m_Used += count;
    return true;
}

} // namespace Fire2D::RHI::D3D12
