#pragma once

// Мипы и переворот строк для Fire2DTexc: box-filter 2x2 по каждой оси,
// (w, h) -> (max(w/2, 1), max(h/2, 1)). 8 бит (1 или 4 канала) и float (RGB).

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace Texc {

inline std::vector<uint8_t> Downsample2x(const uint8_t* src, uint32_t srcW, uint32_t srcH, uint32_t channels) {
    const uint32_t dstW = std::max<uint32_t>(srcW / 2, 1);
    const uint32_t dstH = std::max<uint32_t>(srcH / 2, 1);
    std::vector<uint8_t> dst(static_cast<std::size_t>(dstW) * dstH * channels);
    for (uint32_t y = 0; y < dstH; ++y) {
        for (uint32_t x = 0; x < dstW; ++x) {
            const uint32_t sx0 = std::min(x * 2,     srcW - 1);
            const uint32_t sx1 = std::min(x * 2 + 1, srcW - 1);
            const uint32_t sy0 = std::min(y * 2,     srcH - 1);
            const uint32_t sy1 = std::min(y * 2 + 1, srcH - 1);
            for (uint32_t c = 0; c < channels; ++c) {
                const uint32_t sum = src[(sy0 * srcW + sx0) * channels + c] + src[(sy0 * srcW + sx1) * channels + c] +
                                     src[(sy1 * srcW + sx0) * channels + c] + src[(sy1 * srcW + sx1) * channels + c];
                dst[(y * dstW + x) * channels + c] = static_cast<uint8_t>(sum / 4);
            }
        }
    }
    return dst;
}

inline std::vector<float> Downsample2x(const float* src, uint32_t srcW, uint32_t srcH, uint32_t channels) {
    const uint32_t dstW = std::max<uint32_t>(srcW / 2, 1);
    const uint32_t dstH = std::max<uint32_t>(srcH / 2, 1);
    std::vector<float> dst(static_cast<std::size_t>(dstW) * dstH * channels);
    for (uint32_t y = 0; y < dstH; ++y) {
        for (uint32_t x = 0; x < dstW; ++x) {
            const uint32_t sx0 = std::min(x * 2,     srcW - 1);
            const uint32_t sx1 = std::min(x * 2 + 1, srcW - 1);
            const uint32_t sy0 = std::min(y * 2,     srcH - 1);
            const uint32_t sy1 = std::min(y * 2 + 1, srcH - 1);
            for (uint32_t c = 0; c < channels; ++c)
                dst[(y * dstW + x) * channels + c] =
                    0.25f * (src[(sy0 * srcW + sx0) * channels + c] + src[(sy0 * srcW + sx1) * channels + c] +
                             src[(sy1 * srcW + sx0) * channels + c] + src[(sy1 * srcW + sx1) * channels + c]);
        }
    }
    return dst;
}

// Цепочка уровней от mip0 (только он, если !mipmaps).
template <typename T>
std::vector<std::vector<T>> BuildMipChain(std::vector<T> mip0, uint32_t w, uint32_t h, uint32_t channels, bool mipmaps) {
    std::vector<std::vector<T>> mips;
    mips.push_back(std::move(mip0));
    while (mipmaps && (w > 1 || h > 1)) {
        auto next = Downsample2x(mips.back().data(), w, h, channels);
        w = std::max<uint32_t>(w / 2, 1);
        h = std::max<uint32_t>(h / 2, 1);
        mips.push_back(std::move(next));
    }
    return mips;
}

inline std::vector<std::vector<uint8_t>> BuildMips(std::vector<uint8_t> mip0, uint32_t w, uint32_t h,
                                                   uint32_t channels, bool mipmaps) {
    return BuildMipChain(std::move(mip0), w, h, channels, mipmaps);
}

inline std::vector<std::vector<float>> BuildFloatMips(std::vector<float> mip0, uint32_t w, uint32_t h, bool mipmaps) {
    return BuildMipChain(std::move(mip0), w, h, 3u, mipmaps);
}

// Строки сверху вниз <-> снизу вверх, на месте.
template <typename T>
void FlipRows(std::vector<T>& px, uint32_t w, uint32_t h, uint32_t channels) {
    const std::size_t row = std::size_t(w) * channels;
    std::vector<T> tmp(row);
    for (uint32_t y = 0; y < h / 2; ++y) {
        T* a = px.data() + y * row;
        T* b = px.data() + (h - 1 - y) * row;
        std::memcpy(tmp.data(), a, row * sizeof(T));
        std::memcpy(a, b, row * sizeof(T));
        std::memcpy(b, tmp.data(), row * sizeof(T));
    }
}

} // namespace Texc
