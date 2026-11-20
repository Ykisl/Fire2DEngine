#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <string_view>

namespace Fire2D::Localization {

// Язык - выбор перевода и меню языков без строк в коде игры:
//   switch (Platform::GetSystemLanguage()) {
//       case Language::Russian:           LoadStrings("ru");      break;
//       case Language::ChineseSimplified: LoadStrings("zh-Hans"); break;
//       default:                          LoadStrings("en");
//   }
// Все языки ISO 639-1 (в порядке кодов) + Filipino + варианты, на которые игры
// делят переводы (как Steam / Unity): китайский упрощённый и традиционный,
// португальский Бразилии, испанский Латинской Америки. Запасной перевод для
// варианта - BaseLanguage (PortugueseBrazil -> Portuguese).
//
// Unknown     - язык не определён или не из списка (тег целиком - Locale::tag).
// Unsupported - платформа не умеет сообщить язык (только Platform::GetSystemLanguage).
//
// В настройки сохраняй код (LanguageCode / LanguageFromCode), а не число.
enum class Language : uint16_t {
    Unknown,
    Unsupported,

    Afar,                // aa
    Abkhazian,           // ab
    Avestan,             // ae
    Afrikaans,           // af
    Akan,                // ak
    Amharic,             // am
    Aragonese,           // an
    Arabic,              // ar
    Assamese,            // as
    Avaric,              // av
    Aymara,              // ay
    Azerbaijani,         // az
    Bashkir,             // ba
    Belarusian,          // be
    Bulgarian,           // bg
    Bislama,             // bi
    Bambara,             // bm
    Bengali,             // bn
    Tibetan,             // bo
    Breton,              // br
    Bosnian,             // bs
    Catalan,             // ca
    Chechen,             // ce
    Chamorro,            // ch
    Corsican,            // co
    Cree,                // cr
    Czech,               // cs
    ChurchSlavic,        // cu
    Chuvash,             // cv
    Welsh,               // cy
    Danish,              // da
    German,              // de
    Divehi,              // dv
    Dzongkha,            // dz
    Ewe,                 // ee
    Greek,               // el
    English,             // en
    Esperanto,           // eo
    Spanish,             // es
    Estonian,            // et
    Basque,              // eu
    Persian,             // fa
    Fula,                // ff
    Finnish,             // fi
    Fijian,              // fj
    Faroese,             // fo
    French,              // fr
    WesternFrisian,      // fy
    Irish,               // ga
    ScottishGaelic,      // gd
    Galician,            // gl
    Guarani,             // gn
    Gujarati,            // gu
    Manx,                // gv
    Hausa,               // ha
    Hebrew,              // he
    Hindi,               // hi
    HiriMotu,            // ho
    Croatian,            // hr
    HaitianCreole,       // ht
    Hungarian,           // hu
    Armenian,            // hy
    Herero,              // hz
    Interlingua,         // ia
    Indonesian,          // id
    Interlingue,         // ie
    Igbo,                // ig
    SichuanYi,           // ii
    Inupiaq,             // ik
    Ido,                 // io
    Icelandic,           // is
    Italian,             // it
    Inuktitut,           // iu
    Japanese,            // ja
    Javanese,            // jv
    Georgian,            // ka
    Kongo,               // kg
    Kikuyu,              // ki
    Kuanyama,            // kj
    Kazakh,              // kk
    Kalaallisut,         // kl
    Khmer,               // km
    Kannada,             // kn
    Korean,              // ko
    Kanuri,              // kr
    Kashmiri,            // ks
    Kurdish,             // ku
    Komi,                // kv
    Cornish,             // kw
    Kyrgyz,              // ky
    Latin,               // la
    Luxembourgish,       // lb
    Ganda,               // lg
    Limburgish,          // li
    Lingala,             // ln
    Lao,                 // lo
    Lithuanian,          // lt
    LubaKatanga,         // lu
    Latvian,             // lv
    Malagasy,            // mg
    Marshallese,         // mh
    Maori,               // mi
    Macedonian,          // mk
    Malayalam,           // ml
    Mongolian,           // mn
    Marathi,             // mr
    Malay,               // ms
    Maltese,             // mt
    Burmese,             // my
    Nauru,               // na
    NorwegianBokmal,     // nb
    NorthNdebele,        // nd
    Nepali,              // ne
    Ndonga,              // ng
    Dutch,               // nl
    NorwegianNynorsk,    // nn
    Norwegian,           // no
    SouthNdebele,        // nr
    Navajo,              // nv
    Nyanja,              // ny
    Occitan,             // oc
    Ojibwa,              // oj
    Oromo,               // om
    Odia,                // or
    Ossetic,             // os
    Punjabi,             // pa
    Pali,                // pi
    Polish,              // pl
    Pashto,              // ps
    Portuguese,          // pt
    Quechua,             // qu
    Romansh,             // rm
    Rundi,               // rn
    Romanian,            // ro
    Russian,             // ru
    Kinyarwanda,         // rw
    Sanskrit,            // sa
    Sardinian,           // sc
    Sindhi,              // sd
    NorthernSami,        // se
    Sango,               // sg
    Sinhala,             // si
    Slovak,              // sk
    Slovenian,           // sl
    Samoan,              // sm
    Shona,               // sn
    Somali,              // so
    Albanian,            // sq
    Serbian,             // sr
    Swati,               // ss
    SouthernSotho,       // st
    Sundanese,           // su
    Swedish,             // sv
    Swahili,             // sw
    Tamil,               // ta
    Telugu,              // te
    Tajik,               // tg
    Thai,                // th
    Tigrinya,            // ti
    Turkmen,             // tk
    Tagalog,             // tl
    Tswana,              // tn
    Tongan,              // to
    Turkish,             // tr
    Tsonga,              // ts
    Tatar,               // tt
    Twi,                 // tw
    Tahitian,            // ty
    Uyghur,              // ug
    Ukrainian,           // uk
    Urdu,                // ur
    Uzbek,               // uz
    Venda,               // ve
    Vietnamese,          // vi
    Volapuk,             // vo
    Walloon,             // wa
    Wolof,               // wo
    Xhosa,               // xh
    Yiddish,             // yi
    Yoruba,              // yo
    Zhuang,              // za
    Chinese,             // zh
    Zulu,                // zu

    // --- не из ISO 639-1: Filipino (fil) и варианты, на которые игры делят переводы ---
    Filipino,            // fil
    ChineseSimplified,   // zh-Hans
    ChineseTraditional,  // zh-Hant
    PortugueseBrazil,    // pt-BR
    SpanishLatinAmerica, // es-419

    Count
};

// Код для файлов перевода и настроек: "ru", "zh-Hans", "pt-BR", "es-419", "fil".
// Unknown / Unsupported - "".
FIRE2D_EXPORT const char* LanguageCode(Language language);

// Имя по-английски: "Russian", "Chinese (Simplified)"; "Unknown", "Unsupported".
FIRE2D_EXPORT const char* LanguageName(Language language);

// Самоназвание (UTF-8) для меню выбора языка: "Русский", "简体中文",
// "Português (Brasil)". Unknown / Unsupported - "". Глифы - в шрифте меню.
FIRE2D_EXPORT const char* LanguageNativeName(Language language);

// Язык по коду или тегу: регистр и '_' не важны, кодировка и модификатор POSIX
// отбрасываются. "ru", "ru-RU", "pt_BR.UTF-8", "zh-TW" -> ChineseTraditional,
// "es-MX" -> SpanishLatinAmerica, устаревшие "iw" / "in" -> Hebrew / Indonesian.
// Не из списка, пусто, "C" - Unknown. То же, что Locale::Parse(code).language.
FIRE2D_EXPORT Language LanguageFromCode(std::string_view code);

// Базовый язык варианта: ChineseSimplified / ChineseTraditional -> Chinese,
// PortugueseBrazil -> Portuguese, SpanishLatinAmerica -> Spanish; прочие - сами.
FIRE2D_EXPORT Language BaseLanguage(Language language);

} // namespace Fire2D::Localization
