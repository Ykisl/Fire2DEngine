#pragma once

#include <cstddef>
#include <cstdint>

// BC7 (BPTC UNORM) - блочное сжатие текстур GPU: блок 4x4 пикселя RGBA8 ->
// 16 байт (8 бит на пиксель, вчетверо меньше RGBA8). Восемь режимов блока:
// 1-3 области (разбиения из таблиц формата), концы с p-битами, отдельный
// канал альфы с поворотом (режимы 4, 5). Формат - стандарт D3D11+ / GL BPTC:
// блоки читает любая видеокарта с поддержкой BC7.
//
//   uint8_t block[16];
//   Bc7::EncodeBlock(pixels, block);              // pixels: 16 * RGBA8, строки сверху вниз
//   Bc7::DecodeBlock(block, pixels);              // распаковка (бит в бит как у GPU)
//
// Картинка целиком - IO::BlockCompression (BlockCompression.h).

namespace Fire2D::IO::Bc7 {

inline constexpr std::size_t kBlockBytes = 16;

// Качество кодирования: сколько режимов и разбиений перебирается.
//   Fast   - режим 6 + две области (1) с лучшими 2 разбиениями: в разы быстрее;
//   Normal - все режимы, лучшие разбиения по оценке, уточнение концов;
//   Slow   - больше разбиений и итераций уточнения (офлайн-сборка релиза).
enum class Quality : uint8_t { Fast, Normal, Slow };

struct EncodeOptions {
    Quality quality = Quality::Normal;
    // Вес альфы в ошибке относительно R/G/B (1 - как любой канал).
    float   alphaWeight = 1.0f;
};

// pixels - 16 пикселей RGBA8 (64 байта), строка за строкой сверху вниз.
void EncodeBlock(const uint8_t pixels[64], uint8_t block[kBlockBytes],
                 const EncodeOptions& options = {});

// Распаковка блока в 16 пикселей RGBA8. Зарезервированный режим (байт 0 = 0) -
// прозрачный чёрный, как у GPU.
void DecodeBlock(const uint8_t block[kBlockBytes], uint8_t pixels[64]);

} // namespace Fire2D::IO::Bc7
