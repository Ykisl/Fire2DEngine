#pragma once

#include "Fire2D/IO/Sprite/Layout/FsprHeader.h"
#include "Fire2D/IO/Sprite/SpriteData.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Запечённый ассет отдельного спрайта (.fspr) <-> IO::SpriteData. Единственное
// место, которое знает раскладку файла: движок читает, Fire2DSpritec пишет. Только
// заголовки - тул без движка. Картинка - отдельный текстурный ассет (texturePath).
//
//   IO::SpriteData sprite;
//   if (!IO::ReadSpriteData(bytes.data(), bytes.size(), sprite, &error)) ...
//   std::vector<uint8_t> file = IO::WriteSpriteData(sprite);
//
// Раскладка (Layout/): FsprHeader (56 байт) + пул строк (имя, затем путь текстуры).

namespace Fire2D::IO {

inline constexpr char     kFsprBinaryMagic[4] = { 'F', '2', 'S', 'P' };
inline constexpr uint16_t kFsprBinaryVersion  = 2;

// Байты начинаются с магии запечённого спрайта.
inline bool IsSerializedSprite(const void* data, std::size_t size) {
    return data && size >= sizeof(FsprHeader) && std::memcmp(data, kFsprBinaryMagic, 4) == 0;
}

inline bool ReadSpriteData(const void* data, std::size_t size, SpriteData& out, std::string* error = nullptr) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedSprite(data, size)) return fail("not a cooked sprite (no F2SP header)");
    const auto* p = static_cast<const uint8_t*>(data);
    FsprHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.version != 1 && h.version != kFsprBinaryVersion) return fail("unsupported .fspr version - re-cook the sprite");
    const auto headerSize = sizeof(FsprHeader) + (h.version == 2 ? sizeof(FsprRegion) : 0);
    if (h.stringPoolOffset < headerSize || h.stringPoolOffset > size || h.stringPoolSize > size - h.stringPoolOffset)
        return fail("string pool out of bounds");
    auto inPool = [&](uint32_t offset, uint32_t length) {
        return uint64_t(offset) + length <= h.stringPoolSize;
    };
    if (!inPool(h.nameOffset, h.nameLen) || !inPool(h.texturePathOffset, h.texturePathLen))
        return fail("sprite strings out of the string pool");
    const char* pool = reinterpret_cast<const char*>(p + h.stringPoolOffset);
    out = SpriteData{};
    if (h.version == 2) {
        FsprRegion region;
        std::memcpy(&region, p + sizeof h, sizeof region);
        out.uvRect = {region.x, region.y, region.width, region.height};
        out.pixelsPerUnit = region.pixelsPerUnit;
    }
    out.name.assign(pool + h.nameOffset, h.nameLen);
    out.texturePath.assign(pool + h.texturePathOffset, h.texturePathLen);
    out.width  = h.pixelW;
    out.height = h.pixelH;
    out.pivot  = { h.pivotX, h.pivotY };
    return out.IsValid(error);
}

// Запись (данные IsValid); пустой вектор - данные битые (причина в error).
inline std::vector<uint8_t> WriteSpriteData(const SpriteData& data, std::string* error = nullptr) {
    if (!data.IsValid(error)) return {};
    FsprHeader h{};
    std::memcpy(h.magic, kFsprBinaryMagic, 4);
    // Retain byte-for-byte v1 output for a whole texture at the default scale.
    const auto& uv = data.uvRect;
    const bool region = uv.x != 0 || uv.y != 0 || uv.width != 1 || uv.height != 1 || data.pixelsPerUnit != 100;
    h.version           = region ? kFsprBinaryVersion : 1;
    h.nameOffset        = 0;
    h.nameLen           = uint16_t(data.name.size());
    h.texturePathOffset = uint32_t(data.name.size());
    h.texturePathLen    = uint16_t(data.texturePath.size());
    h.pivotX            = data.pivot.x;
    h.pivotY            = data.pivot.y;
    h.pixelW            = data.width;
    h.pixelH            = data.height;
    h.stringPoolOffset  = sizeof(FsprHeader) + (region ? sizeof(FsprRegion) : 0);
    h.stringPoolSize    = uint32_t(data.name.size() + data.texturePath.size());

    std::vector<uint8_t> out(h.stringPoolOffset + h.stringPoolSize);
    std::memcpy(out.data(), &h, sizeof h);
    if (region) {
        const FsprRegion extra{uv.x, uv.y, uv.width, uv.height, data.pixelsPerUnit};
        std::memcpy(out.data() + sizeof h, &extra, sizeof extra);
    }
    std::memcpy(out.data() + h.stringPoolOffset, data.name.data(), data.name.size());
    std::memcpy(out.data() + h.stringPoolOffset + data.name.size(), data.texturePath.data(), data.texturePath.size());
    return out;
}

} // namespace Fire2D::IO
