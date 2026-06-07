#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Биты для FontBinaryHeader::flags.
enum : uint32_t {
    // Атлас — SDF (sample.a = signed distance, 0.5 = edge). Runtime
    // выбирает Text shader с smoothstep по distance.
    kFontFlag_SDF = 1u << 0,
};

} // namespace Fire2D::Graphics
