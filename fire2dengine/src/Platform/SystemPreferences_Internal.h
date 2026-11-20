#pragma once

#include "Fire2D/Platform/SystemTheme.h"

#include <optional>
#include <string>

// Внутренние per-OS примитивы для SystemPreferences.cpp. Реализуются в
// SystemPreferences_Win32.cpp / SystemPreferences_Generic.cpp (выбор CMake'ом).
namespace Fire2D::Platform::detail {

// Тег языка интерфейса ОС как есть ("ru-RU", "ru_RU.UTF-8").
// nullopt - платформа не умеет; "" - не удалось определить.
std::optional<std::string> SystemLanguageTag();

// Тема оформления ОС.
SystemTheme QuerySystemTheme();

} // namespace Fire2D::Platform::detail
