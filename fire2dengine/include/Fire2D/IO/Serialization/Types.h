#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Fire2D::IO::Serialization {

using FieldId  = uint64_t;
using TypeId   = uint64_t;
using ObjectId = uint64_t;

enum class ReadStatus : uint8_t {
    Ok,
    Missing,
    Error,
};

struct Error {
    std::size_t offset = 0;
    std::string message;

    explicit operator bool() const { return !message.empty(); }
};

template <class T>
struct AssetRef {
    std::string uri;

    bool Empty() const { return uri.empty(); }
    explicit operator bool() const { return !Empty(); }
};

constexpr uint64_t HashId(std::string_view text) {
    uint64_t hash = 14695981039346656037ull;
    for (const unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

constexpr FieldId FieldIdOf(std::string_view name) { return HashId(name); }
constexpr TypeId  TypeIdOf(std::string_view name)  { return HashId(name); }

} // namespace Fire2D::IO::Serialization
