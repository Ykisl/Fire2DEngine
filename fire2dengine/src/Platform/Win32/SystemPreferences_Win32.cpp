// Windows: язык отображения пользователя (список предпочитаемых языков
// интерфейса, первый - текущий) и тема приложений из настроек персонализации
// (Параметры -> Персонализация -> Цвета -> "Режим приложения по умолчанию").

#include "../SystemPreferences_Internal.h"

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace Fire2D::Platform::detail {

namespace {

std::string Narrow(const wchar_t* s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(std::size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n, nullptr, nullptr);
    return out;
}

} // namespace

std::optional<std::string> SystemLanguageTag() {
    // Список "ru-RU\0en-US\0\0"; первый - язык, которым сейчас говорит Windows.
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 1) {
        std::wstring list(size, L'\0');
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, list.data(), &size) && list[0])
            return Narrow(list.c_str());
    }
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0) > 0)
        return Narrow(name);
    return std::string();
}

SystemTheme QuerySystemTheme() {
    DWORD value = 1;
    DWORD size  = sizeof(value);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER,
                                        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                                        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
    if (status == ERROR_SUCCESS)        return value ? SystemTheme::Light : SystemTheme::Dark;
    if (status == ERROR_FILE_NOT_FOUND) return SystemTheme::Unsupported;   // Windows без тёмной темы приложений
    return SystemTheme::Unknown;
}

} // namespace Fire2D::Platform::detail
