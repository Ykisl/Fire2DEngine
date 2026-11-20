#pragma once

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <initializer_list>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

// Сборка массива списком: Json::Array{ 1, "two", 3.0, Json::Object{} }. Json::Array{} - пустой.
class Array {
public:
    Array() = default;
    Array(std::initializer_list<Value> items) : m_Items(items) {}

private:
    friend class Value;
    std::vector<Value> m_Items;
};

} // namespace Fire2D::IO::Serialization::Json
