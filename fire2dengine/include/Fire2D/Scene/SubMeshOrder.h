#pragma once

#include "Fire2D/Graphics/Material.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Fire2D {

// Порядок отрисовки сабмешей одного рендерера: по очереди материала
// (непрозрачные раньше полупрозрачных), при равной - по индексу. Полупрозрачный
// сабмеш (румянец поверх лица) рисуется после непрозрачных того же меша.
// Сабмеши без материала пропускаются. materialFor(i) -> Graphics::Material*.
template<typename MaterialFor>
void SubMeshDrawOrder(uint32_t subMeshCount, MaterialFor&& materialFor, std::vector<uint32_t>& out) {
    out.clear();
    for (uint32_t i = 0; i < subMeshCount; ++i)
        if (materialFor(i)) out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](uint32_t a, uint32_t b) {
        return materialFor(a)->RenderQueue() < materialFor(b)->RenderQueue();
    });
}

// Очередь рендерера с несколькими материалами - наименьшая из них: рендерер
// попадает в проход своих непрозрачных сабмешей, полупрозрачные рисуются
// сразу за ними (SubMeshDrawOrder). -1 - материалов нет.
template<typename MaterialFor>
int SubMeshMinRenderQueue(uint32_t subMeshCount, MaterialFor&& materialFor) {
    int queue = -1;
    for (uint32_t i = 0; i < subMeshCount; ++i)
        if (const Graphics::Material* m = materialFor(i))
            queue = queue < 0 ? m->RenderQueue() : std::min(queue, m->RenderQueue());
    return queue;
}

} // namespace Fire2D
