#pragma once

#include <Fire2D/IO/Texture/TextureData.h>
#include <string>

namespace Fire2D::IO {

// RGBE input, linear top-down RGBA16F output. Failed reads leave out intact.
bool IsRadiance(const void* bytes, std::size_t size);
bool DecodeRadiance(const void* bytes, std::size_t size, TextureData& out, std::string* error = nullptr,
                    std::size_t prefix = 0, std::size_t tailReserve = 0);

} // namespace Fire2D::IO
