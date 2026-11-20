#include "Fire2D/Platform/SystemPreferences.h"
#include "SystemPreferences_Internal.h"

namespace Fire2D::Platform {

Localization::Locale GetSystemLocale() {
    const std::optional<std::string> tag = detail::SystemLanguageTag();
    if (!tag) {
        Localization::Locale unsupported;
        unsupported.language = Localization::Language::Unsupported;
        return unsupported;
    }
    return Localization::Locale::Parse(*tag);
}

Localization::Language GetSystemLanguage() { return GetSystemLocale().language; }

SystemTheme GetSystemTheme() { return detail::QuerySystemTheme(); }

const char* SystemThemeName(SystemTheme theme) {
    switch (theme) {
        case SystemTheme::Unsupported: return "Unsupported";
        case SystemTheme::Light:       return "Light";
        case SystemTheme::Dark:        return "Dark";
        default:                       return "Unknown";
    }
}

} // namespace Fire2D::Platform
