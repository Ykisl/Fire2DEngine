#pragma once

#include "Fire2D/IO/Fpck/FpckCodec.h"
#include "Fire2D/IO/Fpck/FpckEntry.h"
#include "Fire2D/IO/Fpck/FpckHeader.h"

#include <cstdint>

// .fpck (Fire2D Package) - bundle с произвольным набором ассетов. Один
// project обычно паковывает все assets/ в один .fpck (опционально несколько
// при group-split). Лежит либо отдельным файлом, либо inline внутри .fres.
//
// LAYOUT (little-endian, fields packed):
//
//   FpckHeader                  (32 байта)
//   FpckEntry[entryCount]       (по 32 байта)
//   StringPool                  (UTF-8 имена, stringPoolSize байт)
//   Data blob                   (per-entry compressed bytes)
//
// All offsets - абсолютные от начала файла (для inline-внутри-.fres всё
// добавляется к смещению inline-блока).

namespace Fire2D::IO {

inline constexpr char     kFpckBinaryMagic[4] = { 'F', 'P', 'C', 'K' };
inline constexpr uint16_t kFpckBinaryVersion  = 1;

} // namespace Fire2D::IO
