// Localization::Language / Locale и Platform::GetSystemLocale / GetSystemTheme:
// таблица языков (каждый код читается обратно в свой язык), разбор тегов BCP 47
// и POSIX (нормализация, варианты перевода, устаревшие коды, мусор), запрос к ОС.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Platform/SystemPreferences.h>

#include <cstdio>
#include <cstring>
#include <string>

using namespace Fire2D;
using Localization::Language;
using Localization::Locale;

void RunLocalizationTests() {
    Test::Suite s("Localization");

    // ---------- таблица ----------
    {
        int roundTrip = 0, named = 0, iso = 0;
        const int total = int(Language::Count) - 2;
        for (int i = 2; i < int(Language::Count); ++i) {
            const auto l = Language(i);
            roundTrip += Localization::LanguageFromCode(Localization::LanguageCode(l)) == l;
            named += *Localization::LanguageName(l) && *Localization::LanguageNativeName(l);
            iso   += std::strlen(Localization::LanguageCode(l)) == 2;
            if (Localization::LanguageFromCode(Localization::LanguageCode(l)) != l)
                CHECK_MSG(false, Localization::LanguageCode(l));
        }
        CHECK_MSG(roundTrip == total, "every language code parses back to its language");
        CHECK_MSG(named == total, "every language has an English and a native name");
        CHECK_MSG(iso == 183, "all ISO 639-1 languages");
        CHECK(*Localization::LanguageCode(Language::Unknown) == 0 && *Localization::LanguageCode(Language::Unsupported) == 0);
        CHECK(std::string(Localization::LanguageName(Language::Unsupported)) == "Unsupported");
        CHECK(*Localization::LanguageCode(Language(60000)) == 0);
        CHECK(std::string(Localization::LanguageCode(Language::Russian)) == "ru" &&
              std::string(Localization::LanguageNativeName(Language::Russian)) == "Русский");
        CHECK(std::string(Localization::LanguageCode(Language::ChineseSimplified)) == "zh-Hans" &&
              std::string(Localization::LanguageNativeName(Language::ChineseTraditional)) == "繁體中文");
        CHECK(std::string(Localization::LanguageName(Language::SpanishLatinAmerica)) == "Spanish (Latin America)");
        CHECK(Localization::BaseLanguage(Language::PortugueseBrazil) == Language::Portuguese &&
              Localization::BaseLanguage(Language::ChineseTraditional) == Language::Chinese &&
              Localization::BaseLanguage(Language::SpanishLatinAmerica) == Language::Spanish &&
              Localization::BaseLanguage(Language::Russian) == Language::Russian);
    }

    // ---------- разбор тегов ----------
    {
        struct Case { const char* in; Language language; const char* tag; const char* code; const char* script; const char* region; };
        const Case cases[] = {
            { "ru-RU",              Language::Russian,             "ru-RU",      "ru",  "",     "RU" },
            { "ru_RU.UTF-8",        Language::Russian,             "ru-RU",      "ru",  "",     "RU" },
            { "EN-us",              Language::English,             "en-US",      "en",  "",     "US" },
            { "en-US-u-ca-gregory", Language::English,             "en-US",      "en",  "",     "US" },
            { "en-",                Language::English,             "en",         "en",  "",     "" },
            { "de-u-co-phonebk",    Language::German,              "de",         "de",  "",     "" },
            { "pt_BR.UTF-8",        Language::PortugueseBrazil,    "pt-BR",      "pt",  "",     "BR" },
            { "pt-PT",              Language::Portuguese,          "pt-PT",      "pt",  "",     "PT" },
            { "zh-Hans-CN",         Language::ChineseSimplified,   "zh-Hans-CN", "zh",  "Hans", "CN" },
            { "zh-CN",              Language::ChineseSimplified,   "zh-CN",      "zh",  "",     "CN" },
            { "zh_TW.Big5",         Language::ChineseTraditional,  "zh-TW",      "zh",  "",     "TW" },
            { "zh-HK",              Language::ChineseTraditional,  "zh-HK",      "zh",  "",     "HK" },
            { "zh-hant",            Language::ChineseTraditional,  "zh-Hant",    "zh",  "Hant", "" },
            { "zh-yue-HK",          Language::ChineseTraditional,  "zh-HK",      "zh",  "",     "HK" },
            { "zh",                 Language::Chinese,             "zh",         "zh",  "",     "" },
            { "es-419",             Language::SpanishLatinAmerica, "es-419",     "es",  "",     "419" },
            { "es-MX",              Language::SpanishLatinAmerica, "es-MX",      "es",  "",     "MX" },
            { "es_US",              Language::SpanishLatinAmerica, "es-US",      "es",  "",     "US" },
            { "es-ES",              Language::Spanish,             "es-ES",      "es",  "",     "ES" },
            { "sr_RS@latin",        Language::Serbian,             "sr-Latn-RS", "sr",  "Latn", "RS" },
            { "sr-cYRL-rs",         Language::Serbian,             "sr-Cyrl-RS", "sr",  "Cyrl", "RS" },
            { "sh",                 Language::Serbian,             "sr-Latn",    "sr",  "Latn", "" },
            { "iw-IL",              Language::Hebrew,              "he-IL",      "he",  "",     "IL" },
            { "in",                 Language::Indonesian,          "id",         "id",  "",     "" },
            { "fil-PH",             Language::Filipino,            "fil-PH",     "fil", "",     "PH" },
            { "nb-NO",              Language::NorwegianBokmal,     "nb-NO",      "nb",  "",     "NO" },
            { "ca-ES-valencia",     Language::Catalan,             "ca-ES",      "ca",  "",     "ES" },
            { "haw-US",             Language::Unknown,             "haw-US",     "haw", "",     "US" },
        };
        int ok = 0;
        for (const Case& c : cases) {
            const Locale l = Locale::Parse(c.in);
            const bool good = l.language == c.language && l.tag == c.tag && l.languageCode == c.code &&
                              l.script == c.script && l.region == c.region;
            ok += good;
            if (!good) CHECK_MSG(false, c.in);
        }
        CHECK_MSG(ok == int(std::size(cases)), "BCP 47 and POSIX tags: normalized, variants resolved");

        const char* junk[] = { "", "C", "C.UTF-8", "POSIX", "x-klingon", "i-klingon", "123", "e", "english", "r1" };
        int rejected = 0;
        for (const char* j : junk) {
            const Locale l = Locale::Parse(j);
            const bool empty = l.language == Language::Unknown && l.tag.empty() && l.languageCode.empty();
            rejected += empty;
            if (!empty) CHECK_MSG(false, j);
        }
        CHECK_MSG(rejected == int(std::size(junk)), "no language - Unknown with an empty tag");
        CHECK(Localization::LanguageFromCode("UK") == Language::Ukrainian && Localization::LanguageFromCode("ja_JP") == Language::Japanese);
    }

    // ---------- ОС ----------
    {
        CHECK(std::string(Platform::SystemThemeName(Platform::SystemTheme::Dark)) == "Dark" &&
              std::string(Platform::SystemThemeName(Platform::SystemTheme::Unsupported)) == "Unsupported");
        const Locale             sys   = Platform::GetSystemLocale();
        const Platform::SystemTheme theme = Platform::GetSystemTheme();
        std::printf("    system: locale '%s' -> %s (%s), theme %s\n", sys.tag.c_str(), Localization::LanguageName(sys.language),
                    Localization::LanguageNativeName(sys.language), Platform::SystemThemeName(theme));
        CHECK(Platform::GetSystemLanguage() == sys.language);
#if defined(_WIN32)
        CHECK_MSG(sys.language != Language::Unsupported && !sys.tag.empty(), "Windows reports its display language");
        CHECK_MSG(theme == Platform::SystemTheme::Light || theme == Platform::SystemTheme::Dark,
                  "Windows 10/11 reports the app theme");
#endif
    }
}
