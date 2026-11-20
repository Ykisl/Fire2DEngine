#pragma once

#include "Fire2D/IO/Serialization/Json/Naming.h"
#include "Fire2D/IO/Serialization/Json/WriteOptions.h"

namespace Fire2D::IO::Serialization::Json {

// Запись структур (ToValue / Serialize).
struct SerializeOptions {
    WriteOptions write;                   // формат текста (Serialize)
    Naming       naming     = Naming::AsIs;
    bool         writeNulls = false;      // пустой std::optional - "key": null, а не пропуск ключа
};

} // namespace Fire2D::IO::Serialization::Json
