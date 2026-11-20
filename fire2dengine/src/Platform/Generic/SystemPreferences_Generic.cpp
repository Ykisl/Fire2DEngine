// Прочие платформы. Linux - язык из переменных окружения локали (порядок
// gettext); тема - позже (xdg-desktop-portal, org.freedesktop.appearance
// color-scheme через D-Bus). Web (navigator.language, prefers-color-scheme),
// Android (AConfiguration_getLanguage/getCountry, AConfiguration_getUiModeNight)
// и macOS (NSLocale, AppleInterfaceStyle) - Unsupported, пока не сделаны.

#include "../SystemPreferences_Internal.h"

#include <cstdlib>
#include <string_view>

namespace Fire2D::Platform::detail {

std::optional<std::string> SystemLanguageTag() {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__APPLE__)
    return std::nullopt;
#else
    // gettext: локаль сообщений = LC_ALL, иначе LC_MESSAGES, иначе LANG; список
    // LANGUAGE ("uk:ru:en") главнее, если локаль не "C" / "POSIX".
    auto env = [](const char* name) -> std::string_view {
        const char* v = std::getenv(name);
        return v ? std::string_view(v) : std::string_view();
    };
    std::string_view locale = env("LC_ALL");
    if (locale.empty()) locale = env("LC_MESSAGES");
    if (locale.empty()) locale = env("LANG");
    if (locale.empty() || locale == "C" || locale.rfind("C.", 0) == 0 || locale == "POSIX") return std::string();
    const std::string_view languages = env("LANGUAGE");
    const std::string_view first     = languages.substr(0, languages.find(':'));
    return std::string(first.empty() ? locale : first);
#endif
}

SystemTheme QuerySystemTheme() { return SystemTheme::Unsupported; }

} // namespace Fire2D::Platform::detail
