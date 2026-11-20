#pragma once

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <string>

namespace Fire2D::IO::Serialization::Json {

// Пара "ключ - значение" объекта: for (auto& [key, value] : doc.Items()).
struct Member {
    std::string key;
    Value       value;
};

} // namespace Fire2D::IO::Serialization::Json
