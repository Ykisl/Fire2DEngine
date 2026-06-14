#pragma once

#include "Fire2D/RHI/CompareOp.h"

namespace Fire2D::RHI {

// По умолчанию depth-тест выключен - типичный 2D-движок рисует в порядке
// очереди (painter's algorithm). Включи если нужен 3D или depth-prepass.
struct DepthState {
    bool      testEnabled  = false;
    bool      writeEnabled = true;
    CompareOp compare      = CompareOp::LessEqual;
};

} // namespace Fire2D::RHI
