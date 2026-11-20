#pragma once

#include "Fire2D/IO/Serialization/Json/DuplicateKeys.h"

namespace Fire2D::IO::Serialization::Json {

// Разбор по умолчанию - строгий RFC 8259 (ответы сервера, обмен данными).
// Jsonc() - для файлов, которые пишут руками: комментарии и висячие запятые.
struct ParseOptions {
    bool          allowComments       = false;   // // до конца строки и /* ... */
    bool          allowTrailingCommas = false;   // [1, 2,] и {"a": 1,}
    int           maxDepth            = 256;     // вложенность массивов/объектов, 1..4096
    DuplicateKeys duplicateKeys       = DuplicateKeys::LastWins;

    static ParseOptions Jsonc() {
        ParseOptions o;
        o.allowComments       = true;
        o.allowTrailingCommas = true;
        return o;
    }
};

} // namespace Fire2D::IO::Serialization::Json
