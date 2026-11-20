#pragma once

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

// Сборка объекта списком: Json::Object{ { "score", 1200 }, { "tags", Json::Array{ "pvp" } } }.
// Json::Object{} - пустой объект. Повтор ключа - остаётся последнее значение.
class Object {
public:
    Object() = default;
    Object(std::initializer_list<std::pair<std::string_view, Value>> members) {
        m_Members.reserve(members.size());
        for (const auto& [key, value] : members) m_Members.emplace_back(std::string(key), value);
    }

private:
    friend class Value;
    std::vector<std::pair<std::string, Value>> m_Members;
};

} // namespace Fire2D::IO::Serialization::Json
