#include "Fire2D/IO/Texture/Codec/Bc6h.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::IO::Bc6h {

namespace {

constexpr uint16_t kMaxHalf = 0x7BFF;   // 65504

} // namespace

uint16_t FloatToHalf(float value) {
    uint32_t x;
    std::memcpy(&x, &value, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    x &= 0x7FFFFFFFu;
    uint32_t o;
    if (x > 0x7F800000u) {
        o = 0;                                            // NaN
    } else if (x >= 0x477FF000u) {
        o = kMaxHalf;                                     // > 65504 и Inf - предел
    } else if (x < 0x38800000u) {
        // Денормализованные: сложение с 0.5f сдвигает мантиссу на место (округление к чётному).
        const uint32_t magic = 126u << 23;
        float fx, fm;
        std::memcpy(&fx, &x, 4);
        std::memcpy(&fm, &magic, 4);
        fx += fm;
        uint32_t r;
        std::memcpy(&r, &fx, 4);
        o = r - magic;
    } else {
        const uint32_t odd = (x >> 13) & 1u;
        x += 0xC8000FFFu + odd;                           // смена смещения порядка 127 -> 15 + округление
        o = std::min<uint32_t>(x >> 13, kMaxHalf);
    }
    return uint16_t(sign | o);
}

float HalfToFloat(uint16_t half) {
    const uint32_t sign = uint32_t(half & 0x8000u) << 16;
    const uint32_t exp  = (half >> 10) & 0x1Fu;
    const uint32_t mant = half & 0x3FFu;
    if (exp == 0) {
        const float v = float(mant) * (1.0f / 16777216.0f);   // mant * 2^-24
        return sign ? -v : v;
    }
    const uint32_t bits = exp == 31 ? (sign | 0x7F800000u | (mant << 13))
                                    : (sign | ((exp + 112u) << 23) | (mant << 13));
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

} // namespace Fire2D::IO::Bc6h
