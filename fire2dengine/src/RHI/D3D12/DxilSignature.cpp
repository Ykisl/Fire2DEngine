// DXBC-контейнер: "DXBC" + хэш(16) + версия(4) + размер(4) + число чанков(4) +
// смещения чанков; чанк = FourCC(4) + размер(4) + данные. Сигнатура: число
// элементов(4) + смещение элементов(4); элемент ISG1 - 32 байта (поток, имя,
// индекс, SV-тип, тип компонента, регистр, маски, мин. точность), ISGN - 24
// байта (без потока и точности). Имена - смещения от начала данных чанка.

#include "DxilSignature.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::RHI::D3D12 {

namespace {

uint32_t U32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

} // namespace

bool ParseDxilInputSignature(const void* container, std::size_t size, std::vector<DxilInputElement>& out) {
    out.clear();
    const auto* base = static_cast<const uint8_t*>(container);
    if (!base || size < 32 || std::memcmp(base, "DXBC", 4) != 0) return false;
    const uint32_t chunkCount = U32(base + 28);
    if (32 + std::size_t(chunkCount) * 4 > size) return false;

    for (uint32_t c = 0; c < chunkCount; ++c) {
        const uint32_t chunkOffset = U32(base + 32 + c * 4);
        if (std::size_t(chunkOffset) + 8 > size) return false;
        const uint8_t* chunk = base + chunkOffset;
        const bool isg1 = std::memcmp(chunk, "ISG1", 4) == 0;
        const bool isgn = std::memcmp(chunk, "ISGN", 4) == 0;
        if (!isg1 && !isgn) continue;

        const uint32_t chunkSize = U32(chunk + 4);
        const uint8_t* data      = chunk + 8;
        if (std::size_t(chunkOffset) + 8 + chunkSize > size || chunkSize < 8) return false;
        const uint32_t count       = U32(data);
        const uint32_t firstOffset = U32(data + 4);
        const uint32_t stride      = isg1 ? 32u : 24u;
        if (std::size_t(firstOffset) + std::size_t(count) * stride > chunkSize) return false;

        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t* e = data + firstOffset + i * stride;
            if (isg1) e += 4;   // Stream
            const uint32_t nameOffset = U32(e);
            if (nameOffset >= chunkSize) return false;
            const char* name = reinterpret_cast<const char*>(data + nameOffset);
            const std::size_t maxLen = chunkSize - nameOffset;
            DxilInputElement el;
            el.semantic.assign(name, strnlen(name, maxLen));
            el.semanticIndex = U32(e + 4);
            el.systemValue   = U32(e + 8) != 0;   // 0 = обычный атрибут
            el.reg           = U32(e + 16);
            out.push_back(std::move(el));
        }
        std::stable_sort(out.begin(), out.end(),
                         [](const DxilInputElement& a, const DxilInputElement& b) { return a.reg < b.reg; });
        return true;
    }
    return false;
}

} // namespace Fire2D::RHI::D3D12
