#pragma once

#include "Fire2D/IO/Serialization/Types.h"

#include <cstddef>
#include <span>

namespace Fire2D::IO::Serialization::Iris {

using Fire2D::IO::Serialization::Error;
using Fire2D::IO::Serialization::FieldId;
using Fire2D::IO::Serialization::FieldIdOf;
using Fire2D::IO::Serialization::HashId;
using Fire2D::IO::Serialization::ObjectId;
using Fire2D::IO::Serialization::ReadStatus;
using Fire2D::IO::Serialization::TypeId;
using Fire2D::IO::Serialization::TypeIdOf;

inline constexpr uint8_t FormatVersion = 1;
inline constexpr std::size_t MaxValueSize = UINT32_MAX;

enum class WireType : uint8_t {
    Null      = 0,
    Bool      = 1,
    Int       = 2,
    UInt      = 3,
    Float     = 4,
    String    = 5,
    Bytes     = 6,
    Object    = 7,
    Array     = 8,
    ObjectRef = 9,
    AssetRef  = 10,
};

struct FieldView {
    FieldId                  id = 0;
    WireType                 type = WireType::Null;
    std::span<const uint8_t> data;
    std::size_t              offset = 0;
};

} // namespace Fire2D::IO::Serialization::Iris
