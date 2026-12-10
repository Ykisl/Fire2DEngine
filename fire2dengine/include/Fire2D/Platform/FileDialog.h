#pragma once

#include "Fire2D/Fire2DExport.h"

#include <string>
#include <vector>

namespace Fire2D { class IWindowGraphicsOutput; }

// Платформенный фасад системных файловых диалогов (выбор файла пользователем:
// импорт, "открыть...", первый запуск с внешними данными). Механизм per-OS
// живёт в translation unit (FileDialog_Win32.cpp / FileDialog_Generic.cpp,
// выбор CMake'ом); игра зовёт фасад без #ifdef по ОС.
//
// Все строки - UTF-8. На Windows узкие file-API CRT (fopen/ifstream) читают
// путь как UTF-8 только при UTF-8 ANSI code page процесса (manifest
// <activeCodePage>UTF-8</activeCodePage>, Windows 10 1903+); без него путь с
// символами вне ANSI code page нужно перекодировать самому.
namespace Fire2D::Platform {

// Строка списка типов диалога: подпись и шаблоны через ';' ("*.gba;*.bin").
struct FileDialogFilter {
    std::string name;
    std::string patterns;
};

struct OpenFileDialogDesc {
    std::string                   title;            // пусто = заголовок ОС
    std::vector<FileDialogFilter> filters;          // пусто = все файлы
    std::string                   defaultDirectory; // если ОС не помнит последний каталог
    const IWindowGraphicsOutput*  owner = nullptr;  // модально к этому окну
};

enum class FileDialogResult {
    Selected,     // path = выбранный файл
    Cancelled,    // пользователь закрыл диалог
    Unsupported,  // на этой платформе нет системного диалога (web, пока POSIX)
    Failed        // диалог не создался (детали в логе)
};

// Показывает системный диалог открытия одного существующего файла и блокирует
// до его закрытия. Звать с главного потока (окно owner'а на время диалога
// неактивно, кадры не идут). path меняется только при Selected.
FIRE2D_EXPORT FileDialogResult OpenFileDialog(const OpenFileDialogDesc& desc, std::string& path);

// Системный выбор существующей папки. filters в desc игнорируются.
FIRE2D_EXPORT FileDialogResult PickFolderDialog(const OpenFileDialogDesc& desc, std::string& path);

// true если OpenFileDialog умеет показать диалог на этой платформе.
FIRE2D_EXPORT bool HasFileDialogs();

} // namespace Fire2D::Platform
