#pragma once

#include <cstdint>

// Бинарный формат запечённых ProjectSettings (F2PS). Кукер Fire2DSettingsc
// пишет его per-platform, движок embed'ит как C++-массив (как kShader_*/
// kIcon_Default) и читает на рантайме через Fire2D::ProjectSettings.
//
// LAYOUT (little-endian, packed):
//   char     magic[4] = 'F','2','P','S'
//   uint16_t version  = kProjectSettingsVersion
//   uint16_t count                                   // число key-value пар
//   count × {
//       uint16_t keyLen; char key[keyLen];
//       uint16_t valLen; char val[valLen];           // UTF-8, без нуль-терминатора
//   }
//
// Поля - простые строки (company/product/version/...). Per-platform значения
// РЕЗОЛВЯТСЯ кукером под целевую платформу при сборке - рантайм видит плоский
// набор, без platform-логики.
namespace Fire2D::IO {

inline constexpr char     kProjectSettingsMagic[4] = { 'F', '2', 'P', 'S' };
inline constexpr uint16_t kProjectSettingsVersion  = 1;

} // namespace Fire2D::IO
