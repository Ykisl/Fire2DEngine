#pragma once

#include "D3D12Common.h"

#include <vector>

namespace Fire2D::RHI::D3D12 {

// Дескрипторы вне шейдера (RTV / DSV / SRV-источники для копирования в
// таблицы): страницы по 256, освобождённые - в список свободных. RTV/DSV
// читаются при записи команды, SRV копируются в видимое кольцо перед
// отрисовкой - поэтому освобождать можно сразу, без ожидания GPU.
class CpuDescriptors {
public:
    void Init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type);
    D3D12_CPU_DESCRIPTOR_HANDLE Allocate();
    void Free(D3D12_CPU_DESCRIPTOR_HANDLE handle);

private:
    static constexpr uint32_t kPageSize = 256;

    ID3D12Device*                             m_Device = nullptr;
    D3D12_DESCRIPTOR_HEAP_TYPE                m_Type   = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    uint32_t                                  m_Increment = 0;
    std::vector<ComPtr<ID3D12DescriptorHeap>> m_Pages;
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE>  m_Free;
};

} // namespace Fire2D::RHI::D3D12
