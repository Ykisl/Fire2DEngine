#pragma once

#include "Fire2D/IO/Fres/FresAssetEntry.h"
#include "Fire2D/IO/Fres/FresFpckEntry.h"
#include "Fire2D/IO/Fres/FresFpckFlags.h"
#include "Fire2D/IO/Fres/FresHeader.h"

#include <cstdint>

// .fres (Fire2D Resource) — точка входа для игры. Содержит:
//   1. Список .fpck (inline или external) с CRC для integrity-check.
//   2. Глобальный path-index: для каждого asset path → (fpckIndex, entryIndex).
//      Mount парсит только index, .fpck'и лениво подключаются по требованию.
//
// LAYOUT (little-endian, fields packed):
//
//   FresHeader                       (32 байта)
//   FresFpckEntry[fpckCount]         (по 40 байт)
//   FresAssetEntry[assetCount]       (по 16 байт)
//   StringPool                       (UTF-8, общий для fpck-имён, external-путей
//                                     и asset-путей; stringPoolSize байт)
//   [optional] Inline FPCK blobs     (per FresFpckEntry с Inline flag)

namespace Fire2D::IO {

inline constexpr char     kFresBinaryMagic[4] = { 'F', 'R', 'E', 'S' };
inline constexpr uint16_t kFresBinaryVersion  = 1;

} // namespace Fire2D::IO
