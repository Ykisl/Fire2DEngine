#pragma once

#include <string>

// Внутренние per-OS примитивы для PlatformPaths.cpp. Реализуются в
// PlatformPaths_Win32.cpp / PlatformPaths_Generic.cpp (выбор CMake'ом).
// Общая композиция (identity, склейка company/product, mkdir, кэш) - в
// PlatformPaths.cpp, чтобы не дублировать по платформам.
namespace Fire2D::Platform::detail {

// Корень per-user app-data (БЕЗ company/product). Windows: %APPDATA%.
// POSIX: $XDG_DATA_HOME или ~/.local/share. Web: виртуальный mount.
std::string SystemAppDataRoot();

// Каталог запущенного исполняемого файла.
std::string SystemExecutableDir();

// Корень временных файлов (temp).
std::string SystemTempDir();

} // namespace Fire2D::Platform::detail
