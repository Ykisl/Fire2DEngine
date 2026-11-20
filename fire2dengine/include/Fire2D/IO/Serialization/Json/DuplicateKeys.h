#pragma once

#include <cstdint>

namespace Fire2D::IO::Serialization::Json {

// Что делать с повтором ключа в объекте при разборе.
enum class DuplicateKeys : uint8_t {
    LastWins,   // как большинство разборщиков: остаётся последнее значение
    Error,      // ошибка разбора (строгая проверка конфигов и протоколов)
};

} // namespace Fire2D::IO::Serialization::Json
