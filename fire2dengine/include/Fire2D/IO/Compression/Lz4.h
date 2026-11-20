#pragma once

#include "Fire2D/IO/Compression/CompressionLevel.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

// LZ4 (свой код движка, без сторонних библиотек): сжатие быстрое, распаковка -
// гигабайты в секунду. Форматы стандартные: блоки читает любой LZ4-декодер,
// кадры (.lz4) открывает утилита lz4.
//
//   namespace Lz4 = Fire2D::IO::Compression::Lz4;
//
//   // Сейв / файл / пакет: самоописывающий кадр (размер + контрольная сумма внутри).
//   std::vector<uint8_t> packed = Lz4::Compress(bytes);
//   std::vector<uint8_t> restored;
//   std::string error;
//   if (!Lz4::Decompress(packed, restored, &error)) FIRE2D_WARN(error);
//
//   // Свой формат, где размер уже хранится (как .fpck): сырой блок.
//   std::vector<uint8_t> block(Lz4::CompressBound(raw.size()));
//   block.resize(Lz4::CompressBlock(raw.data(), raw.size(), block.data(), block.size(),
//                                   CompressionLevel::Max));
//   Lz4::DecompressBlock(block.data(), block.size(), out.data(), rawSize);
namespace Fire2D::IO::Compression::Lz4 {

// ---- Кадр: стандартный LZ4 Frame (.lz4) ------------------------------------
// Магия, размер содержимого, xxHash32 заголовка и содержимого, блоки по 4 МБ.
// Накладные расходы ~19 байт; повреждённые данные распознаются надёжно.

std::vector<uint8_t> Compress(std::span<const uint8_t> data,
                              CompressionLevel level = CompressionLevel::Fast);
std::vector<uint8_t> Compress(const void* data, std::size_t size,
                              CompressionLevel level = CompressionLevel::Fast);

// Распаковать кадр (или несколько подряд - содержимое склеивается; пропускаемые
// кадры LZ4 игнорируются). false - не LZ4, обрезано, повреждено или не сошлась
// контрольная сумма; причина - в *error. out заменяется (ёмкость переиспользуется).
// Кадры со словарём (DictID) не поддерживаются - false с объяснением.
bool Decompress(std::span<const uint8_t> frame, std::vector<uint8_t>& out,
                std::string* error = nullptr);

// Начинаются ли байты с магии кадра LZ4 - отличить сжатое от несжатого.
bool IsFrame(std::span<const uint8_t> bytes);

// ---- Блок: сырой LZ4 без заголовка ------------------------------------------
// Размер распакованного хранит вызывающий. Блок - до ~2 ГБ (kMaxBlockInput).

inline constexpr std::size_t kMaxBlockInput = 0x7E000000;

// Сколько места под сжатый блок хватит в худшем случае (несжимаемые данные).
// 0 - srcSize больше kMaxBlockInput.
std::size_t CompressBound(std::size_t srcSize);

// Сжать src в dst. Возвращает размер блока; 0 - не поместилось в dstCapacity
// (бери CompressBound) или srcSize > kMaxBlockInput.
std::size_t CompressBlock(const void* src, std::size_t srcSize, void* dst, std::size_t dstCapacity,
                          CompressionLevel level = CompressionLevel::Fast);

// Распаковать блок ровно в dstSize байт. false - блок повреждён или распаковывается
// не ровно в dstSize. Никогда не читает за src + srcSize и не пишет за dst + dstSize.
bool DecompressBlock(const void* src, std::size_t srcSize, void* dst, std::size_t dstSize);

} // namespace Fire2D::IO::Compression::Lz4
