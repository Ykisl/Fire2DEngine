#include "../PlatformPaths_Internal.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdlib>
#include <filesystem>

namespace Fire2D::Platform::detail {

std::string SystemAppDataRoot() {
    // %APPDATA% (Roaming) - стандартное место per-user данных приложений.
    if (const char* appdata = std::getenv("APPDATA"); appdata && appdata[0])
        return appdata;
    // Fallbacks: профиль пользователя → temp.
    if (const char* prof = std::getenv("USERPROFILE"); prof && prof[0])
        return prof;
    std::error_code ec;
    return std::filesystem::temp_directory_path(ec).string();
}

std::string SystemExecutableDir() {
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        std::error_code ec;
        return std::filesystem::current_path(ec).string();
    }
    std::error_code ec;
    std::filesystem::path p = std::filesystem::path(buf).parent_path();
    return p.string();
}

std::string SystemTempDir() {
    std::error_code ec;
    auto t = std::filesystem::temp_directory_path(ec);   // читает %TMP%/%TEMP%
    if (!ec) return t.string();
    if (const char* tmp = std::getenv("TEMP"); tmp && tmp[0]) return tmp;
    return ".";
}

} // namespace Fire2D::Platform::detail
