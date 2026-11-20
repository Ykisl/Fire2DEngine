#pragma once

#include "Fire2D/IO/Manifest/ManifestAssetType.h"
#include "Fire2D/IO/Manifest/ManifestEntry.h"
#include "Fire2D/IO/Manifest/ManifestHeader.h"
#include "Fire2D/IO/Manifest/ManifestTextureFlags.h"

#include <cstdint>

// .manifest (Fire2D Manifest) - prebake'нутый список ассетов для preload'а.
// Один манифест на сцену / экран / фазу игры. Runtime парсит, потом
// `Manifest::Preload()` грузит все entries в AssetManager-кэш заранее
// (чтобы избежать stutter mid-gameplay).
//
// LAYOUT (little-endian, packed):
//
//   ManifestHeader              (28 байт)
//   ManifestEntry[entryCount]   (по 24 байта)
//   StringPool                  (UTF-8 paths + group имена, stringPoolSize байт)

namespace Fire2D::IO {

inline constexpr char     kManifestBinaryMagic[4] = { 'F', '2', 'D', 'M' };
inline constexpr uint16_t kManifestBinaryVersion  = 1;

} // namespace Fire2D::IO
