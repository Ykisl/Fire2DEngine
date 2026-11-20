#pragma once

#include "Fire2D/IO/Serialization/Json/Naming.h"
#include "Fire2D/IO/Serialization/Json/ParseOptions.h"

namespace Fire2D::IO::Serialization::Json {

// Чтение структур (FromValue / Deserialize). По умолчанию прощающее: нет поля -
// остаётся значение по умолчанию из структуры, лишние ключи игнорируются.
struct DeserializeOptions {
    ParseOptions parse;                   // разбор текста (Deserialize)
    Naming       naming        = Naming::AsIs;
    bool         requireAll    = false;   // нет обязательного поля (не std::optional) - ошибка
    bool         rejectUnknown = false;   // ключ, которого нет в структуре, - ошибка
};

} // namespace Fire2D::IO::Serialization::Json
