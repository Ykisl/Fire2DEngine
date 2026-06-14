#pragma once

#include <cstdint>

namespace Fire2D::RHI {

enum class CullMode : uint8_t {
    Off,    // двусторонние полигоны (типично для 2D)
    Front,
    Back,
};

// Направление обхода вершин, считающееся «лицевой» стороной.
// OpenGL по умолчанию - CCW (counter-clockwise).
enum class FrontFace : uint8_t {
    CCW,
    CW,
};

// Дефолт - Off: для 2D-спрайтов отсечение по граням бесполезно
// (спрайты всегда фронтально к камере).
struct CullState {
    CullMode  mode      = CullMode::Off;
    FrontFace frontFace = FrontFace::CCW;
};

} // namespace Fire2D::RHI
