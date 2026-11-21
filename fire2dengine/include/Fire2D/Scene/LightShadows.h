#pragma once

#include <cstdint>

namespace Fire2D {

// Тени источника света (Unity LightShadows).
enum class LightShadows : uint8_t {
    None,   // без теней (дефолт)
    Hard,   // одна выборка карты теней - чёткий край
    Soft,   // 3x3 выборки со сравнением - мягкий край
};

} // namespace Fire2D
