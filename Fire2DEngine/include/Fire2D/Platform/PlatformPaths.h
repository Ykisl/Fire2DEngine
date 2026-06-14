#pragma once

#include <string>

// Платформенный фасад путей файловой системы (аналог Unity Application.*Path).
// Кросс-платформенно даёт игре места для сейвов/настроек, ассетов и temp.
// Механизм per-OS живёт в translation unit (PlatformPaths_Win32.cpp /
// PlatformPaths_Generic.cpp, выбор CMake'ом); общая композиция -
// PlatformPaths.cpp. Application/Window зовут фасад без #ifdef по ОС.
//
// Application проставляет identity автоматически из WindowDesc::company/product;
// зови напрямую только если работаешь без Application (тулы и т.п.).
namespace Fire2D::Platform {

// Идентичность приложения для persistentDataPath. Application зовёт это в
// InitInfrastructure из WindowDesc. company/product группируют сейвы
// (Unity companyName/productName). Сбрасывает кэш PersistentDataPath.
void SetAppIdentity(std::string company, std::string product);

// Per-user писчий каталог для сейвов/настроек, переживает перезапуски.
// Создаётся при первом вызове. Аналог Unity Application.persistentDataPath.
//   Windows: %APPDATA%/<company>/<product>
//   POSIX:   $XDG_DATA_HOME (или ~/.local/share)/<company>/<product>
//   Web:     виртуальный путь (см. caveat в .cpp - нужен IDBFS для персиста)
// Возвращается UTF-8/locale-narrow строка, консистентная с движковым file-IO.
const std::string& PersistentDataPath();

// Каталог исполняемого файла (рядом обычно лежат ассеты/.fres). Read-mostly.
// Аналог Unity Application.dataPath (упрощённо - корень рядом с exe).
const std::string& DataPath();

// Временный/кэш-каталог (ОС может чистить). Аналог Application.temporaryCachePath.
const std::string& TemporaryCachePath();

} // namespace Fire2D::Platform
