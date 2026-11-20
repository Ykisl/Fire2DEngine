#pragma once

#include <cstdint>

namespace Fire2D::IO::Serialization::Json {

// Тип значения JSON (RFC 8259). Число одно: целое оно или дробное - Value::IsInteger.
enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

// "null" / "boolean" / "number" / "string" / "array" / "object" - для сообщений об ошибках.
inline const char* TypeName(Type t) {
    switch (t) {
        case Type::Null:   return "null";
        case Type::Bool:   return "boolean";
        case Type::Number: return "number";
        case Type::String: return "string";
        case Type::Array:  return "array";
        case Type::Object: return "object";
    }
    return "?";
}

} // namespace Fire2D::IO::Serialization::Json
