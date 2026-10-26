#pragma once

#include <cstddef>
#include <cstdint>

// Дефолтная window-иконка движка как F2DI-блоб (см. IO/Icon/IconHeader.h).
// Определение генерит Fire2DIconc --emit-cpp в Fire2D_DefaultIcon.cpp
// (target_sources в Fire2DEngine). Доступно только когда определён
// FIRE2D_HAS_DEFAULT_ICON (т.е. FIRE2D_BUILD_TOOLS=ON на билде движка).
namespace Fire2D::Platform {

extern const std::uint8_t kIcon_Default[];
extern const std::size_t  kIcon_Default_Size;

} // namespace Fire2D::Platform
