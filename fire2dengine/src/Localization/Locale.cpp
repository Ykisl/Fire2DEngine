// Locale::Parse: тег BCP 47 (Windows, Android, macOS, браузер) или POSIX-локаль
// (Linux: LANG=ru_RU.UTF-8). Берём язык, письменность и регион; расширения
// (-u-..., -x-...) и вариантные подтеги отбрасываем - для выбора перевода и
// формата они не нужны.

#include "Fire2D/Localization/Locale.h"
#include "Language_Internal.h"

#include <algorithm>
#include <array>
#include <string>

namespace Fire2D::Localization {

namespace {

bool IsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
char Lower(char c)   { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
char Upper(char c)   { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; }

bool AllOf(std::string_view s, bool (*pred)(char)) {
    return !s.empty() && std::all_of(s.begin(), s.end(), pred);
}

// Устаревшие коды ISO 639-1, которые до сих пор отдают ОС и Java/Android.
std::string_view Canonical(std::string_view code) {
    if (code == "iw") return "he";
    if (code == "in") return "id";
    if (code == "ji") return "yi";
    if (code == "jw") return "jv";
    if (code == "mo") return "ro";
    if (code == "sh") return "sr";   // сербохорватский - сербский (латиница)
    return code;
}

// Испанский Латинской Америки: 419 + страны региона (и США - так делят Microsoft и Apple).
bool IsLatinAmerica(std::string_view region) {
    static constexpr std::array<std::string_view, 21> kRegions = {
        "419", "AR", "BO", "CL", "CO", "CR", "CU", "DO", "EC", "GT", "HN",
        "MX", "NI", "PA", "PE", "PR", "PY", "SV", "US", "UY", "VE",
    };
    return std::find(kRegions.begin(), kRegions.end(), region) != kRegions.end();
}

Language ResolveLanguage(const Locale& l) {
    if (l.languageCode == "zh") {
        if (l.script == "Hans") return Language::ChineseSimplified;
        if (l.script == "Hant") return Language::ChineseTraditional;
        if (l.region == "TW" || l.region == "HK" || l.region == "MO") return Language::ChineseTraditional;
        if (l.region == "CN" || l.region == "SG" || l.region == "MY") return Language::ChineseSimplified;
        return Language::Chinese;
    }
    if (l.languageCode == "pt" && l.region == "BR") return Language::PortugueseBrazil;
    if (l.languageCode == "es" && IsLatinAmerica(l.region)) return Language::SpanishLatinAmerica;
    return detail::LanguageFromIsoCode(l.languageCode);
}

} // namespace

Locale Locale::Parse(std::string_view text) {
    // POSIX: язык_РЕГИОН.кодировка@модификатор
    std::string_view modifier;
    if (const auto at = text.find('@'); at != std::string_view::npos) {
        modifier = text.substr(at + 1);
        text     = text.substr(0, at);
    }
    if (const auto dot = text.find('.'); dot != std::string_view::npos) text = text.substr(0, dot);

    Locale out;
    std::size_t pos   = 0;
    int         index = 0;     // 0 - язык, дальше - письменность / регион
    while (pos <= text.size()) {
        const std::size_t end = std::min(text.find_first_of("-_", pos), text.size());
        const std::string_view part = text.substr(pos, end - pos);
        pos = end + 1;
        if (index++ == 0) {
            if (part.size() < 2 || part.size() > 3 || !AllOf(part, IsAlpha)) return Locale{};   // "C", "POSIX", "x-..."
            std::string code;
            for (char c : part) code += Lower(c);
            out.languageCode = std::string(Canonical(code));
            if (code == "sh") out.script = "Latn";
            continue;
        }
        if (part.size() <= 1) break;                                  // пусто или расширение (-u-, -x-)
        if (part.size() == 4 && AllOf(part, IsAlpha) && out.script.empty() && out.region.empty()) {
            out.script = std::string(1, Upper(part[0]));
            for (char c : part.substr(1)) out.script += Lower(c);
        } else if (out.region.empty() && ((part.size() == 2 && AllOf(part, IsAlpha)) ||
                                          (part.size() == 3 && AllOf(part, IsDigit)))) {
            for (char c : part) out.region += Upper(c);
        }
        // прочее (extlang "yue", варианты "valencia") - пропускаем
    }
    if (out.script.empty()) {
        if (modifier == "latin")    out.script = "Latn";
        if (modifier == "cyrillic") out.script = "Cyrl";
    }

    out.tag = out.languageCode;
    if (!out.script.empty()) out.tag += "-" + out.script;
    if (!out.region.empty()) out.tag += "-" + out.region;
    out.language = ResolveLanguage(out);
    return out;
}

} // namespace Fire2D::Localization
