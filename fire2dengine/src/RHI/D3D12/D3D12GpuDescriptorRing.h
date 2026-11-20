#pragma once

#include "D3D12Common.h"

namespace Fire2D::RHI::D3D12 {

// Видимая шейдеру куча CBV/SRV/UAV: кольцо из kFramesInFlight сегментов.
// Таблица текстур отрисовки - непрерывный кусок сегмента текущего кадра;
// сегмент переиспользуется, когда GPU закончил этот кадр (BeginFrame).
class GpuDescriptorRing {
public:
    bool Init(ID3D12Device* device, uint32_t perFrame);
    void BeginFrame(uint32_t frameIndex);
    // false - сегмент кадра исчерпан (лимит отрисовок с текстурами за кадр).
    bool Allocate(uint32_t count, D3D12_CPU_DESCRIPTOR_HANDLE& cpu, D3D12_GPU_DESCRIPTOR_HANDLE& gpu);

    ID3D12DescriptorHeap* Heap() const { return m_Heap.Get(); }
    uint32_t              Increment() const { return m_Increment; }

private:
    ComPtr<ID3D12DescriptorHeap> m_Heap;
    uint32_t m_Increment = 0;
    uint32_t m_PerFrame  = 0;
    uint32_t m_Begin     = 0;   // начало сегмента текущего кадра
    uint32_t m_Used      = 0;   // занято в сегменте
};

} // namespace Fire2D::RHI::D3D12
