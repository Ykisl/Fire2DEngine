#include "../PlatformPaths_Internal.h"

#include <cstdlib>
#include <filesystem>

#if !defined(__EMSCRIPTEN__) && (defined(__unix__) || defined(__APPLE__))
    #include <unistd.h>   // readlink
#endif

namespace Fire2D::Platform::detail {

std::string SystemAppDataRoot() {
#if defined(__EMSCRIPTEN__)
    // Web: виртуальный путь. CAVEAT - по умолчанию это MEMFS (НЕ переживает
    // перезагрузку вкладки). Для реального персиста проект должен смонтировать
    // IDBFS на /persistent + вызывать FS.syncfs(false) после записи и
    // FS.syncfs(true) на старте. Это отдельный follow-up (web save-system).
    return "/persistent";
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && xdg[0])
        return xdg;
    if (const char* home = std::getenv("HOME"); home && home[0])
        return std::string(home) + "/.local/share";
    std::error_code ec;
    return std::filesystem::temp_directory_path(ec).string();
#endif
}

std::string SystemExecutableDir() {
#if defined(__EMSCRIPTEN__)
    return "/";   // virtual FS root (preloaded ассеты обычно тут)
#elif defined(__unix__)
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::filesystem::path(buf).parent_path().string();
    }
    std::error_code ec;
    return std::filesystem::current_path(ec).string();
#else
    // macOS и прочее: без platform-специфики берём cwd (best-effort MVP).
    std::error_code ec;
    return std::filesystem::current_path(ec).string();
#endif
}

std::string SystemTempDir() {
#if defined(__EMSCRIPTEN__)
    return "/tmp";
#else
    std::error_code ec;
    auto t = std::filesystem::temp_directory_path(ec);   // читает $TMPDIR
    if (!ec) return t.string();
    if (const char* tmp = std::getenv("TMPDIR"); tmp && tmp[0]) return tmp;
    return "/tmp";
#endif
}

} // namespace Fire2D::Platform::detail
