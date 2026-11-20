#pragma once

#include "Fire2D/Localization/Language.h"

#include <string_view>

namespace Fire2D::Localization::detail {

// Язык по коду ISO 639 строчными ("ru", "fil"); не из списка - Unknown.
// Варианты (zh-Hans, pt-BR...) отсюда не получить - их выбирает Locale::Parse
// по письменности и региону.
Language LanguageFromIsoCode(std::string_view code);

} // namespace Fire2D::Localization::detail
