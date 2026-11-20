#pragma once

namespace Fire2D::IO::Serialization::Json {

// Как писать JSON. По умолчанию - компактно, ключи в порядке добавления.
struct WriteOptions {
    int  indent             = -1;     // -1 - в одну строку; 0 и больше - по строкам с таким отступом
    bool sortKeys           = false;  // ключи объектов по алфавиту (байтово)
    bool escapeUnicode      = false;  // только ASCII: всё остальное как \uXXXX (суррогатами за U+FFFF)
    bool inlineScalarArrays = true;   // с отступом: массив без вложенных массивов/объектов - одной строкой
};

} // namespace Fire2D::IO::Serialization::Json
