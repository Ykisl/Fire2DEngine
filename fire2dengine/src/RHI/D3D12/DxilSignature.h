#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Fire2D::RHI::D3D12 {

// Элемент входной сигнатуры вершинного шейдера (чанк ISG1 / ISGN DXBC-контейнера).
struct DxilInputElement {
    std::string semantic;        // "POSITION", "TEXCOORD", "SV_InstanceID"
    uint32_t    semanticIndex = 0;
    uint32_t    reg           = 0;   // номер входного регистра = порядок объявления
    bool        systemValue   = false;   // SV_* - не из вершинного буфера
};

// Разбор входной сигнатуры DXIL/DXBC-контейнера. Порядок обычных (не SV_)
// элементов по reg совпадает с location'ами glslang (оба - порядок полей
// входной структуры VS), поэтому i-й из них = i-й атрибут vertex layout'а .fgs.
// false - не контейнер или нет входной сигнатуры.
bool ParseDxilInputSignature(const void* container, std::size_t size, std::vector<DxilInputElement>& out);

} // namespace Fire2D::RHI::D3D12
