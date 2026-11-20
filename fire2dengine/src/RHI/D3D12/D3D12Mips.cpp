#include "D3D12Mips.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::RHI::D3D12 {

namespace {

float ToLinear(uint8_t v) {
    const float c = v / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

uint8_t ToSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return uint8_t(std::lround(s * 255.0f));
}

} // namespace

std::vector<std::vector<uint8_t>> BuildMipChain(PixelFormat format, std::vector<uint8_t> level0,
                                                uint32_t width, uint32_t height) {
    std::vector<std::vector<uint8_t>> levels;
    levels.push_back(std::move(level0));
    uint32_t channels = 0;
    switch (format) {
        case PixelFormat::R8:         channels = 1; break;
        case PixelFormat::RG8:        channels = 2; break;
        case PixelFormat::RGB8:
        case PixelFormat::RGBA8:
        case PixelFormat::RGBA8_SRGB: channels = 4; break;
        default:                      return levels;
    }
    const bool srgb = format == PixelFormat::RGBA8_SRGB;
    uint32_t w = width, h = height;
    while (w > 1 || h > 1) {
        const uint32_t nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
        const std::vector<uint8_t>& src = levels.back();
        std::vector<uint8_t> dst(std::size_t(nw) * nh * channels);
        for (uint32_t y = 0; y < nh; ++y) {
            for (uint32_t x = 0; x < nw; ++x) {
                const uint32_t x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1);
                const uint32_t y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
                for (uint32_t c = 0; c < channels; ++c) {
                    auto at = [&](uint32_t sx, uint32_t sy) { return src[(std::size_t(sy) * w + sx) * channels + c]; };
                    const bool linear = srgb && c < 3;   // альфа sRGB-текстуры - линейная
                    uint8_t out;
                    if (linear) {
                        const float avg = (ToLinear(at(x0, y0)) + ToLinear(at(x1, y0)) +
                                           ToLinear(at(x0, y1)) + ToLinear(at(x1, y1))) * 0.25f;
                        out = ToSrgb(avg);
                    } else {
                        out = uint8_t((at(x0, y0) + at(x1, y0) + at(x0, y1) + at(x1, y1) + 2) / 4);
                    }
                    dst[(std::size_t(y) * nw + x) * channels + c] = out;
                }
            }
        }
        levels.push_back(std::move(dst));
        w = nw;
        h = nh;
    }
    return levels;
}

} // namespace Fire2D::RHI::D3D12
