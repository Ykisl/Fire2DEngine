#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::Platform {

// Тема оформления ОС (Platform::GetSystemTheme).
//   Unknown     - платформа умеет сообщить тему, но сейчас не удалось
//   Unsupported - на платформе нет темы или движок её пока не читает
//   Light/Dark  - выбор пользователя
enum class SystemTheme : uint8_t {
    Unknown,
    Unsupported,
    Light,
    Dark,
};

// "Unknown", "Unsupported", "Light", "Dark".
FIRE2D_EXPORT const char* SystemThemeName(SystemTheme theme);

} // namespace Fire2D::Platform
