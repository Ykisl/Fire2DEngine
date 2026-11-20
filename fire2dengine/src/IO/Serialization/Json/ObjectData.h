#pragma once

// Внутреннее устройство объекта Json::Value (не публичный заголовок): ключи в
// порядке добавления + ленивый хеш-индекс при 16+ ключах. Общий для Value.cpp и
// разборщика (тот вставляет ключи без повторного поиска и копирования).

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

// Прозрачный хеш: поиск по string_view без создания std::string.
struct ObjectKeyHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
};

struct Value::ObjectData {
    static constexpr std::size_t kIndexFrom = 16;

    std::vector<Member> members;
    mutable std::unordered_map<std::string, uint32_t, ObjectKeyHash, std::equal_to<>> index;
    mutable bool indexed = false;

    std::size_t Find(std::string_view key) const {
        if (members.size() < kIndexFrom) {
            for (std::size_t i = 0; i < members.size(); ++i)
                if (members[i].key == key) return i;
            return npos;
        }
        if (!indexed) {
            index.clear();
            index.reserve(members.size());
            for (std::size_t i = 0; i < members.size(); ++i) index.emplace(members[i].key, uint32_t(i));
            indexed = true;
        }
        const auto it = index.find(key);
        return it == index.end() ? npos : it->second;
    }

    Value& Append(std::string key) {
        if (indexed) index.emplace(key, uint32_t(members.size()));
        members.push_back({ std::move(key), Value() });
        return members.back().value;
    }

    bool Remove(std::string_view key) {
        const std::size_t i = Find(key);
        if (i == npos) return false;
        members.erase(members.begin() + std::ptrdiff_t(i));
        index.clear();
        indexed = false;
        return true;
    }

    static constexpr std::size_t npos = std::size_t(-1);
};

} // namespace Fire2D::IO::Serialization::Json
