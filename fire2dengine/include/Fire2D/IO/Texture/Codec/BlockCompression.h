#pragma once

#include "Fire2D/IO/Texture/Codec/Bc7.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// Блочное сжатие картинки целиком (BC7 / BC6H): блоки 4x4 по строкам блоков
// сверху вниз, как их ждёт GPU. Края картинки, не кратной 4, достраиваются
// повтором крайнего пикселя (мипы 2x2, 1x1 - тоже блок). Кодирование - на всех
// ядрах (threads = 0) или в заданное число потоков.
//
//   auto blocks = BlockCompression::CompressBc7(rgba, w, h, { Bc7::Quality::Normal });
//   auto rgba2  = BlockCompression::DecompressBc7(blocks.data(), w, h);

namespace Fire2D::IO::BlockCompression {

// Байт на уровень w x h (блоки по 16 байт).
inline std::size_t Bytes(uint32_t width, uint32_t height) {
    return std::size_t((width + 3) / 4) * ((height + 3) / 4) * 16;
}

// rgba - width * height * 4 байт, строки сверху вниз.
std::vector<uint8_t> CompressBc7(const uint8_t* rgba, uint32_t width, uint32_t height,
                                 const Bc7::EncodeOptions& options = {}, unsigned threads = 0);
// rgb - width * height * 3 float (линейные, >= 0).
std::vector<uint8_t> CompressBc6h(const float* rgb, uint32_t width, uint32_t height, unsigned threads = 0);

// -> width * height * 4 байт RGBA8.
std::vector<uint8_t>  DecompressBc7(const uint8_t* blocks, uint32_t width, uint32_t height);
// -> width * height * 4 half (RGBA16F, альфа = 1.0).
std::vector<uint16_t> DecompressBc6h(const uint8_t* blocks, uint32_t width, uint32_t height);

} // namespace Fire2D::IO::BlockCompression
