#pragma once

#include "Fire2D/IO/Serialization/Json/Error.h"
#include "Fire2D/IO/Serialization/Json/Value.h"

namespace Fire2D::IO::Serialization::Json {

// Итог Parse / LoadFile: if (!r) FIRE2D_WARN(r.error.ToString()); else use(r.value);
struct ParseResult {
    Value value;
    Error error;
    bool  ok = false;

    explicit operator bool() const noexcept { return ok; }
};

} // namespace Fire2D::IO::Serialization::Json
