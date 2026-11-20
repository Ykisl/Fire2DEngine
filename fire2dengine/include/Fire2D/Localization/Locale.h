#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Localization/Language.h"

#include <string>
#include <string_view>

namespace Fire2D::Localization {

// Локаль: язык + письменность + регион из тега BCP 47 ("pt-BR", "zh-Hant-TW",
// "es-419") или POSIX ("ru_RU.UTF-8", "sr_RS@latin").
//   Locale loc = Platform::GetSystemLocale();
//   loc.language;   // Language::PortugueseBrazil
//   loc.tag;        // "pt-BR"
//   loc.region;     // "BR" - формат дат и валюты, регион магазина
struct Locale {
    Language    language = Language::Unknown;   // с вариантами: zh-TW -> ChineseTraditional
    std::string tag;            // нормализованный: "pt-BR", "zh-Hant-TW" (без расширений -u- / -x-)
    std::string languageCode;   // ISO 639 строчными: "pt", "zh", "haw" (и у языков не из списка)
    std::string script;         // ISO 15924: "Hans", "Latn"; пусто - не указана
    std::string region;         // ISO 3166 / UN M.49: "BR", "419"; пусто - не указан

    // Разбор тега (регистр и '_' не важны). Пусто, "C", "POSIX", мусор - Locale
    // с Language::Unknown и пустым tag.
    FIRE2D_EXPORT static Locale Parse(std::string_view tag);
};

} // namespace Fire2D::Localization
