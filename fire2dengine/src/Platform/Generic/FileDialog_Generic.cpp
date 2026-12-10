#include "Fire2D/Platform/FileDialog.h"

// Прочие платформы: системного диалога пока нет (web - только <input type=file>
// через JS; Linux - xdg-desktop-portal/GTK, отдельный follow-up). Игра
// показывает свой fallback (путь из командной строки и т.п.).
namespace Fire2D::Platform {

FileDialogResult OpenFileDialog(const OpenFileDialogDesc& /*desc*/, std::string& /*path*/) {
    return FileDialogResult::Unsupported;
}

FileDialogResult PickFolderDialog(const OpenFileDialogDesc& /*desc*/, std::string& /*path*/) {
    return FileDialogResult::Unsupported;
}

bool HasFileDialogs() { return false; }

} // namespace Fire2D::Platform
