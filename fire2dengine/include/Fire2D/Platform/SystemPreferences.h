#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Localization/Language.h"
#include "Fire2D/Localization/Locale.h"
#include "Fire2D/Platform/SystemTheme.h"

// Настройки пользователя в ОС: язык интерфейса и тема оформления. Механизм
// per-OS живёт в translation unit (SystemPreferences_Win32.cpp /
// SystemPreferences_Generic.cpp, выбор CMake'ом); игра зовёт фасад без #ifdef.
//
//   using namespace Fire2D;
//   switch (Platform::GetSystemLanguage()) {
//       case Localization::Language::Russian: LoadStrings("ru"); break;
//       default:                              LoadStrings("en");
//   }
//   if (Platform::GetSystemTheme() == Platform::SystemTheme::Dark) UseDarkMenuSkin();
//
// Значения читаются из ОС при каждом вызове (не кэшируются): пользователь может
// сменить тему, пока игра запущена, - перечитай, например, при возврате фокуса.
//
// Платформы:
//   Windows - язык отображения Windows (GetUserPreferredUILanguages), тема
//             приложений (AppsUseLightTheme; Windows без тёмной темы - Unsupported)
//   Linux   - язык из LANGUAGE / LC_ALL / LC_MESSAGES / LANG; тема - Unsupported
//   Web, Android, macOS - Unsupported (язык и тема), пока не сделаны
namespace Fire2D::Platform {

// Локаль языка интерфейса ОС (не формата дат и чисел). Нет поддержки -
// language = Unsupported; язык не определён / не из списка - Unknown.
FIRE2D_EXPORT Localization::Locale GetSystemLocale();

// Язык интерфейса ОС = GetSystemLocale().language.
FIRE2D_EXPORT Localization::Language GetSystemLanguage();

// Тема оформления ОС.
FIRE2D_EXPORT SystemTheme GetSystemTheme();

} // namespace Fire2D::Platform
