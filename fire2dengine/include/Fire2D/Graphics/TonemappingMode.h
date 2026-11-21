#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Тонмаппер HDR-кадра (Unity Tonemapping.mode + AgX как в Blender 4).
enum class TonemappingMode : uint8_t {
    None,      // без кривой: всё выше 1 обрезается (дефолт)
    Neutral,   // Khronos PBR Neutral: цвета до ~0.8 как есть, выше - мягкое сжатие
    ACES,      // ACES RRT + ODT (аппроксимация Hill): контраст, тёплые света
    AgX,       // AgX (Sobotka): мягкий уход ярких цветов в белый, без "кислотности"
};

} // namespace Fire2D::Graphics
