#pragma once

#include <cstdint>

namespace Fire2D {

// Отбрасывает ли рендерер тень (Unity ShadowCastingMode).
enum class ShadowCastingMode : uint8_t {
    Off,           // не отбрасывает
    On,            // отбрасывает (дефолт); отсечение граней - как у материала
    TwoSided,      // отбрасывает обеими сторонами граней (плоскости, листы)
    ShadowsOnly,   // только тень, сам не рисуется
};

} // namespace Fire2D
