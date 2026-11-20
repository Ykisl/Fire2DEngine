#pragma once

#include "D3D12Common.h"

#include <vector>

namespace Fire2D::RHI::D3D12 {

struct UploadAllocation {
    uint8_t*                  cpu      = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS gpu      = 0;
    ID3D12Resource*           resource = nullptr;
    uint64_t                  offset   = 0;      // смещение внутри resource
};

// Кольцо загрузки (upload heap, всегда отображён): константы и динамические
// вершины кадра пишутся сюда, у каждой отрисовки - своя копия (как в GL, где
// glBufferSubData между отрисовками не портит предыдущие). Страницы кадра
// освобождаются, когда GPU его закончил (BeginFrame того же слота).
class UploadRing {
public:
    void Init(ID3D12Device* device) { m_Device = device; }
    void BeginFrame(uint32_t frameIndex);
    // align - степень двойки (256 для CBV, 512 для строк текстур и т.п.).
    UploadAllocation Allocate(uint64_t size, uint64_t align);

private:
    struct Page {
        ComPtr<ID3D12Resource>    resource;
        uint8_t*                  cpu  = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS gpu  = 0;
        uint64_t                  size = 0;
        uint64_t                  used = 0;
    };
    static constexpr uint64_t kPageSize = 8ull << 20;

    bool NewPage(uint64_t size, Page& out);

    ID3D12Device*     m_Device = nullptr;
    uint32_t          m_Frame  = 0;
    std::vector<Page> m_InUse[kFramesInFlight];
    std::vector<Page> m_Spare;     // стандартные страницы, свободные для повторного использования
};

} // namespace Fire2D::RHI::D3D12
