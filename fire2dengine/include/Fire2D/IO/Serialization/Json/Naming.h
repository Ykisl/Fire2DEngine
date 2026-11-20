#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace Fire2D::IO::Serialization::Json {

// Как имя поля структуры становится ключом JSON (FIRE2D_JSON). Серверные API
// часто ждут snake_case, а поля в C++ - camelCase: переименовывать поля не нужно.
enum class Naming : uint8_t {
    AsIs,         // ключ = имя поля
    SnakeCase,    // playerName, maxHP -> player_name, max_hp
    CamelCase,    // player_name, PlayerName -> playerName
    PascalCase,   // player_name -> PlayerName
};

// Имя поля в стиле naming. Слова режутся по '_' и смене регистра
// (HTTPServer -> HTTP|Server, level2Boss -> level2|Boss).
std::string ApplyNaming(std::string_view name, Naming naming);

} // namespace Fire2D::IO::Serialization::Json
