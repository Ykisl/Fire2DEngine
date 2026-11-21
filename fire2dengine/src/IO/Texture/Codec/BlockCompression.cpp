#include "Fire2D/IO/Texture/Codec/BlockCompression.h"

#include "Fire2D/IO/Texture/Codec/Bc6h.h"

#include <algorithm>
#include <atomic>
#include <thread>

namespace Fire2D::IO::BlockCompression {

namespace {

// Обойти блоки в threads потоков (строки блоков по очереди).
template <typename Fn>
void ForEachBlockRow(uint32_t blockRows, unsigned threads, Fn&& fn) {
    unsigned n = threads ? threads : std::max(1u, std::thread::hardware_concurrency());
    n = std::min<unsigned>(n, std::max(1u, blockRows));
    if (n <= 1) {
        for (uint32_t by = 0; by < blockRows; ++by) fn(by);
        return;
    }
    std::atomic<uint32_t> next{ 0 };
    std::vector<std::thread> pool;
    pool.reserve(n);
    for (unsigned t = 0; t < n; ++t)
        pool.emplace_back([&] {
            for (uint32_t by = next++; by < blockRows; by = next++) fn(by);
        });
    for (auto& th : pool) th.join();
}

} // namespace

std::vector<uint8_t> CompressBc7(const uint8_t* rgba, uint32_t width, uint32_t height,
                                 const Bc7::EncodeOptions& options, unsigned threads) {
    const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    std::vector<uint8_t> out(Bytes(width, height));
    if (!rgba || width == 0 || height == 0) return out;
    ForEachBlockRow(bh, threads, [&](uint32_t by) {
        uint8_t px[64];
        for (uint32_t bx = 0; bx < bw; ++bx) {
            for (uint32_t y = 0; y < 4; ++y)
                for (uint32_t x = 0; x < 4; ++x) {
                    const uint32_t sx = std::min(bx * 4 + x, width - 1);
                    const uint32_t sy = std::min(by * 4 + y, height - 1);
                    const uint8_t* s = rgba + (std::size_t(sy) * width + sx) * 4;
                    std::copy(s, s + 4, px + (y * 4 + x) * 4);
                }
            Bc7::EncodeBlock(px, out.data() + (std::size_t(by) * bw + bx) * 16, options);
        }
    });
    return out;
}

std::vector<uint8_t> CompressBc6h(const float* rgb, uint32_t width, uint32_t height, unsigned threads) {
    const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    std::vector<uint8_t> out(Bytes(width, height));
    if (!rgb || width == 0 || height == 0) return out;
    ForEachBlockRow(bh, threads, [&](uint32_t by) {
        float px[48];
        for (uint32_t bx = 0; bx < bw; ++bx) {
            for (uint32_t y = 0; y < 4; ++y)
                for (uint32_t x = 0; x < 4; ++x) {
                    const uint32_t sx = std::min(bx * 4 + x, width - 1);
                    const uint32_t sy = std::min(by * 4 + y, height - 1);
                    const float* s = rgb + (std::size_t(sy) * width + sx) * 3;
                    std::copy(s, s + 3, px + (y * 4 + x) * 3);
                }
            Bc6h::EncodeBlock(px, out.data() + (std::size_t(by) * bw + bx) * 16);
        }
    });
    return out;
}

std::vector<uint8_t> DecompressBc7(const uint8_t* blocks, uint32_t width, uint32_t height) {
    std::vector<uint8_t> out(std::size_t(width) * height * 4);
    if (!blocks) return out;
    const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    uint8_t px[64];
    for (uint32_t by = 0; by < bh; ++by)
        for (uint32_t bx = 0; bx < bw; ++bx) {
            Bc7::DecodeBlock(blocks + (std::size_t(by) * bw + bx) * 16, px);
            for (uint32_t y = 0; y < 4 && by * 4 + y < height; ++y)
                for (uint32_t x = 0; x < 4 && bx * 4 + x < width; ++x)
                    std::copy(px + (y * 4 + x) * 4, px + (y * 4 + x) * 4 + 4,
                              out.data() + ((std::size_t(by) * 4 + y) * width + bx * 4 + x) * 4);
        }
    return out;
}

std::vector<uint16_t> DecompressBc6h(const uint8_t* blocks, uint32_t width, uint32_t height) {
    std::vector<uint16_t> out(std::size_t(width) * height * 4);
    if (!blocks) return out;
    const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    uint16_t px[48];
    for (uint32_t by = 0; by < bh; ++by)
        for (uint32_t bx = 0; bx < bw; ++bx) {
            Bc6h::DecodeBlock(blocks + (std::size_t(by) * bw + bx) * 16, px);
            for (uint32_t y = 0; y < 4 && by * 4 + y < height; ++y)
                for (uint32_t x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    uint16_t* d = out.data() + ((std::size_t(by) * 4 + y) * width + bx * 4 + x) * 4;
                    const uint16_t* s = px + (y * 4 + x) * 3;
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
                    d[3] = 0x3C00;   // 1.0
                }
        }
    return out;
}

} // namespace Fire2D::IO::BlockCompression
