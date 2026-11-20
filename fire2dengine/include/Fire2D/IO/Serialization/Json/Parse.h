#pragma once

#include "Fire2D/IO/Serialization/Json/ParseOptions.h"
#include "Fire2D/IO/Serialization/Json/ParseResult.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace Fire2D::IO::Serialization::Json {

// Разобрать текст JSON (UTF-8; BOM в начале пропускается). Никогда не бросает:
// ошибка - r.ok == false и r.error с номером строки и столбца.
ParseResult Parse(std::string_view text, const ParseOptions& options = {});
inline ParseResult Parse(std::span<const uint8_t> bytes, const ParseOptions& options = {}) {
    return Parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), options);
}

} // namespace Fire2D::IO::Serialization::Json
