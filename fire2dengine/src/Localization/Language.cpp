// Таблица языков: код, имя по-английски, самоназвание. Строка i - значение
// Language(i). Основа - список ISO 639-1 из пакета iso-639-1 (MIT, Mei Qingguang),
// имена и самоназвания выверены по CLDR (как в списках языков ОС); самоназвания -
// в форме для меню (с заглавной, где у письменности есть регистр).

#include "Fire2D/Localization/Language.h"
#include "Fire2D/Localization/Locale.h"
#include "Language_Internal.h"

#include <iterator>

namespace Fire2D::Localization {

namespace {

struct LanguageInfo {
    const char* code;
    const char* name;
    const char* nativeName;
};

constexpr LanguageInfo kLanguages[] = {
    { "", "Unknown", "" },
    { "", "Unsupported", "" },

    { "aa", "Afar", "Afaraf" },
    { "ab", "Abkhazian", "Аԥсшәа" },
    { "ae", "Avestan", "Avesta" },
    { "af", "Afrikaans", "Afrikaans" },
    { "ak", "Akan", "Akan" },
    { "am", "Amharic", "አማርኛ" },
    { "an", "Aragonese", "Aragonés" },
    { "ar", "Arabic", "العربية" },
    { "as", "Assamese", "অসমীয়া" },
    { "av", "Avaric", "Авар мацӀ" },
    { "ay", "Aymara", "Aymar aru" },
    { "az", "Azerbaijani", "Azərbaycan" },
    { "ba", "Bashkir", "Башҡорт теле" },
    { "be", "Belarusian", "Беларуская" },
    { "bg", "Bulgarian", "Български" },
    { "bi", "Bislama", "Bislama" },
    { "bm", "Bambara", "Bamanankan" },
    { "bn", "Bengali", "বাংলা" },
    { "bo", "Tibetan", "བོད་ཡིག" },
    { "br", "Breton", "Brezhoneg" },
    { "bs", "Bosnian", "Bosanski" },
    { "ca", "Catalan", "Català" },
    { "ce", "Chechen", "Нохчийн" },
    { "ch", "Chamorro", "Chamoru" },
    { "co", "Corsican", "Corsu" },
    { "cr", "Cree", "ᓀᐦᐃᔭᐍᐏᐣ" },
    { "cs", "Czech", "Čeština" },
    { "cu", "Church Slavic", "Ѩзыкъ словѣньскъ" },
    { "cv", "Chuvash", "Чӑваш" },
    { "cy", "Welsh", "Cymraeg" },
    { "da", "Danish", "Dansk" },
    { "de", "German", "Deutsch" },
    { "dv", "Divehi", "ދިވެހި" },
    { "dz", "Dzongkha", "རྫོང་ཁ" },
    { "ee", "Ewe", "Eʋegbe" },
    { "el", "Greek", "Ελληνικά" },
    { "en", "English", "English" },
    { "eo", "Esperanto", "Esperanto" },
    { "es", "Spanish", "Español" },
    { "et", "Estonian", "Eesti" },
    { "eu", "Basque", "Euskara" },
    { "fa", "Persian", "فارسی" },
    { "ff", "Fula", "Fulfulde" },
    { "fi", "Finnish", "Suomi" },
    { "fj", "Fijian", "Vosa Vakaviti" },
    { "fo", "Faroese", "Føroyskt" },
    { "fr", "French", "Français" },
    { "fy", "Western Frisian", "Frysk" },
    { "ga", "Irish", "Gaeilge" },
    { "gd", "Scottish Gaelic", "Gàidhlig" },
    { "gl", "Galician", "Galego" },
    { "gn", "Guarani", "Avañe'ẽ" },
    { "gu", "Gujarati", "ગુજરાતી" },
    { "gv", "Manx", "Gaelg" },
    { "ha", "Hausa", "Hausa" },
    { "he", "Hebrew", "עברית" },
    { "hi", "Hindi", "हिन्दी" },
    { "ho", "Hiri Motu", "Hiri Motu" },
    { "hr", "Croatian", "Hrvatski" },
    { "ht", "Haitian Creole", "Kreyòl ayisyen" },
    { "hu", "Hungarian", "Magyar" },
    { "hy", "Armenian", "Հայերեն" },
    { "hz", "Herero", "Otjiherero" },
    { "ia", "Interlingua", "Interlingua" },
    { "id", "Indonesian", "Bahasa Indonesia" },
    { "ie", "Interlingue", "Interlingue" },
    { "ig", "Igbo", "Asụsụ Igbo" },
    { "ii", "Sichuan Yi", "ꆈꌠꉙ" },
    { "ik", "Inupiaq", "Iñupiaq" },
    { "io", "Ido", "Ido" },
    { "is", "Icelandic", "Íslenska" },
    { "it", "Italian", "Italiano" },
    { "iu", "Inuktitut", "ᐃᓄᒃᑎᑐᑦ" },
    { "ja", "Japanese", "日本語" },
    { "jv", "Javanese", "Jawa" },
    { "ka", "Georgian", "ქართული" },
    { "kg", "Kongo", "Kikongo" },
    { "ki", "Kikuyu", "Gĩkũyũ" },
    { "kj", "Kuanyama", "Kuanyama" },
    { "kk", "Kazakh", "Қазақ тілі" },
    { "kl", "Kalaallisut", "Kalaallisut" },
    { "km", "Khmer", "ខ្មែរ" },
    { "kn", "Kannada", "ಕನ್ನಡ" },
    { "ko", "Korean", "한국어" },
    { "kr", "Kanuri", "Kanuri" },
    { "ks", "Kashmiri", "کٲشُر" },
    { "ku", "Kurdish", "Kurdî" },
    { "kv", "Komi", "Коми кыв" },
    { "kw", "Cornish", "Kernewek" },
    { "ky", "Kyrgyz", "Кыргызча" },
    { "la", "Latin", "Latina" },
    { "lb", "Luxembourgish", "Lëtzebuergesch" },
    { "lg", "Ganda", "Luganda" },
    { "li", "Limburgish", "Limburgs" },
    { "ln", "Lingala", "Lingála" },
    { "lo", "Lao", "ພາສາລາວ" },
    { "lt", "Lithuanian", "Lietuvių" },
    { "lu", "Luba-Katanga", "Kiluba" },
    { "lv", "Latvian", "Latviešu" },
    { "mg", "Malagasy", "Malagasy" },
    { "mh", "Marshallese", "Kajin M̧ajeļ" },
    { "mi", "Maori", "Māori" },
    { "mk", "Macedonian", "Македонски" },
    { "ml", "Malayalam", "മലയാളം" },
    { "mn", "Mongolian", "Монгол" },
    { "mr", "Marathi", "मराठी" },
    { "ms", "Malay", "Melayu" },
    { "mt", "Maltese", "Malti" },
    { "my", "Burmese", "မြန်မာ" },
    { "na", "Nauru", "Dorerin Naoero" },
    { "nb", "Norwegian Bokmål", "Norsk bokmål" },
    { "nd", "North Ndebele", "isiNdebele" },
    { "ne", "Nepali", "नेपाली" },
    { "ng", "Ndonga", "Owambo" },
    { "nl", "Dutch", "Nederlands" },
    { "nn", "Norwegian Nynorsk", "Norsk nynorsk" },
    { "no", "Norwegian", "Norsk" },
    { "nr", "South Ndebele", "isiNdebele" },
    { "nv", "Navajo", "Diné bizaad" },
    { "ny", "Nyanja", "chiCheŵa" },
    { "oc", "Occitan", "Occitan" },
    { "oj", "Ojibwa", "ᐊᓂᔑᓈᐯᒧᐎᓐ" },
    { "om", "Oromo", "Oromoo" },
    { "or", "Odia", "ଓଡ଼ିଆ" },
    { "os", "Ossetic", "Ирон" },
    { "pa", "Punjabi", "ਪੰਜਾਬੀ" },
    { "pi", "Pali", "पाऴि" },
    { "pl", "Polish", "Polski" },
    { "ps", "Pashto", "پښتو" },
    { "pt", "Portuguese", "Português" },
    { "qu", "Quechua", "Runasimi" },
    { "rm", "Romansh", "Rumantsch" },
    { "rn", "Rundi", "Ikirundi" },
    { "ro", "Romanian", "Română" },
    { "ru", "Russian", "Русский" },
    { "rw", "Kinyarwanda", "Ikinyarwanda" },
    { "sa", "Sanskrit", "संस्कृतम्" },
    { "sc", "Sardinian", "Sardu" },
    { "sd", "Sindhi", "سنڌي" },
    { "se", "Northern Sami", "Davvisámegiella" },
    { "sg", "Sango", "Sängö" },
    { "si", "Sinhala", "සිංහල" },
    { "sk", "Slovak", "Slovenčina" },
    { "sl", "Slovenian", "Slovenščina" },
    { "sm", "Samoan", "Gagana fa'a Samoa" },
    { "sn", "Shona", "chiShona" },
    { "so", "Somali", "Soomaali" },
    { "sq", "Albanian", "Shqip" },
    { "sr", "Serbian", "Српски" },
    { "ss", "Swati", "siSwati" },
    { "st", "Southern Sotho", "Sesotho" },
    { "su", "Sundanese", "Basa Sunda" },
    { "sv", "Swedish", "Svenska" },
    { "sw", "Swahili", "Kiswahili" },
    { "ta", "Tamil", "தமிழ்" },
    { "te", "Telugu", "తెలుగు" },
    { "tg", "Tajik", "Тоҷикӣ" },
    { "th", "Thai", "ไทย" },
    { "ti", "Tigrinya", "ትግርኛ" },
    { "tk", "Turkmen", "Türkmençe" },
    { "tl", "Tagalog", "Tagalog" },
    { "tn", "Tswana", "Setswana" },
    { "to", "Tongan", "Lea fakatonga" },
    { "tr", "Turkish", "Türkçe" },
    { "ts", "Tsonga", "Xitsonga" },
    { "tt", "Tatar", "Татар" },
    { "tw", "Twi", "Twi" },
    { "ty", "Tahitian", "Reo Tahiti" },
    { "ug", "Uyghur", "ئۇيغۇرچە" },
    { "uk", "Ukrainian", "Українська" },
    { "ur", "Urdu", "اردو" },
    { "uz", "Uzbek", "Oʻzbek" },
    { "ve", "Venda", "Tshivenḓa" },
    { "vi", "Vietnamese", "Tiếng Việt" },
    { "vo", "Volapuk", "Volapük" },
    { "wa", "Walloon", "Walon" },
    { "wo", "Wolof", "Wolof" },
    { "xh", "Xhosa", "isiXhosa" },
    { "yi", "Yiddish", "ייִדיש" },
    { "yo", "Yoruba", "Yorùbá" },
    { "za", "Zhuang", "Vahcuengh" },
    { "zh", "Chinese", "中文" },
    { "zu", "Zulu", "isiZulu" },

    { "fil", "Filipino", "Filipino" },
    { "zh-Hans", "Chinese (Simplified)", "简体中文" },
    { "zh-Hant", "Chinese (Traditional)", "繁體中文" },
    { "pt-BR", "Portuguese (Brazil)", "Português (Brasil)" },
    { "es-419", "Spanish (Latin America)", "Español (Latinoamérica)" },
};
static_assert(std::size(kLanguages) == std::size_t(Language::Count), "kLanguages must follow enum Language");

const LanguageInfo& Info(Language language) {
    const auto i = std::size_t(language);
    return i < std::size(kLanguages) ? kLanguages[i] : kLanguages[0];
}

} // namespace

const char* LanguageCode(Language language)       { return Info(language).code; }
const char* LanguageName(Language language)       { return Info(language).name; }
const char* LanguageNativeName(Language language) { return Info(language).nativeName; }

Language LanguageFromCode(std::string_view code) { return Locale::Parse(code).language; }

Language BaseLanguage(Language language) {
    switch (language) {
        case Language::ChineseSimplified:
        case Language::ChineseTraditional:  return Language::Chinese;
        case Language::PortugueseBrazil:    return Language::Portuguese;
        case Language::SpanishLatinAmerica: return Language::Spanish;
        default:                            return language;
    }
}

namespace detail {

// Коды вариантов ("zh-Hans") с кодом языка из разбора не совпадут - они не мешают.
Language LanguageFromIsoCode(std::string_view code) {
    for (std::size_t i = 2; i < std::size(kLanguages); ++i)
        if (code == kLanguages[i].code) return Language(i);
    return Language::Unknown;
}

} // namespace detail

} // namespace Fire2D::Localization
