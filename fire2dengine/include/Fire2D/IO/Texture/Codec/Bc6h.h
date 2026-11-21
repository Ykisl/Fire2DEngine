#pragma once

#include <cstddef>
#include <cstdint>

// BC6H (BPTC unsigned float) - блочное сжатие HDR-текстур: блок 4x4 пикселя
// RGB half float -> 16 байт (8 бит на пиксель вместо 48 у RGB16F). Значения >= 0
// (UF16: небо, эмиссия, освещение); альфы нет.
//
//   Bc6h::EncodeBlock(rgb, block);        // rgb: 16 * 3 float (линейные), строки сверху вниз
//   Bc6h::DecodeBlock(block, halfs);      // 16 * 3 half (биты IEEE 754 binary16)
//
// v1 кодирует режимом 11 (одна область, концы по 10 бит, индексы по 4 бита) -
// как быстрые кодировщики BC6H: плавные HDR-градиенты точно, резкий край внутри
// блока - одной прямой в цвете. Распаковка - тоже режим 11 (другие режимы этот
// кодировщик не пишет; их блоки распаковываются в чёрный).

namespace Fire2D::IO::Bc6h {

inline constexpr std::size_t kBlockBytes = 16;

void EncodeBlock(const float rgb[48], uint8_t block[kBlockBytes]);
void DecodeBlock(const uint8_t block[kBlockBytes], uint16_t halfs[48]);

// half float <-> float (округление к ближайшему, без NaN/Inf: значения HDR
// ограничены 65504).
uint16_t FloatToHalf(float value);
float    HalfToFloat(uint16_t half);

} // namespace Fire2D::IO::Bc6h
