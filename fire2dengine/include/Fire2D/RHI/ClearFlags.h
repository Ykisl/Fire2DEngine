#pragma once

#include <cstdint>

namespace Fire2D::RHI {

// Битовые флаги для IRenderDevice::Clear(). Комбинируются по OR.
enum ClearFlagBits : uint32_t {
    ClearFlag_None    = 0u,
    ClearFlag_Color   = 1u << 0,
    ClearFlag_Depth   = 1u << 1,
    ClearFlag_Stencil = 1u << 2,
    ClearFlag_All     = ClearFlag_Color | ClearFlag_Depth | ClearFlag_Stencil,
};

} // namespace Fire2D::RHI
