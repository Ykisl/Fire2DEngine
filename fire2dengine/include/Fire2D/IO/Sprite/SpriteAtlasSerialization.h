#pragma once

#include "Fire2D/IO/Sprite/Layout/FsaHeader.h"
#include "Fire2D/IO/Sprite/Layout/FsaSpriteEntry.h"
#include "Fire2D/IO/Sprite/SpriteAtlasData.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Запечённый ассет атласа спрайтов (.fsa) <-> IO::SpriteAtlasData. Единственное
// место, которое знает раскладку файла: движок читает, Fire2DAtlasc пишет. Только
// заголовки - тул без движка. Картинка атласа - отдельный текстурный ассет
// (texturePath), здесь только описание спрайтов.
//
//   IO::SpriteAtlasData atlas;
//   if (!IO::ReadSpriteAtlasData(bytes.data(), bytes.size(), atlas, &error)) ...
//   std::vector<uint8_t> file = IO::WriteSpriteAtlasData(atlas);
//
// Раскладка (Layout/): FsaHeader (36 байт) + FsaSpriteEntry[spriteCount] (40 байт)
// + пул строк (путь текстуры, затем имена спрайтов; UTF-8).

namespace Fire2D::IO {

inline constexpr char     kFsaBinaryMagic[4] = { 'F', '2', 'D', 'A' };
inline constexpr uint16_t kFsaBinaryVersion  = 1;

// Байты начинаются с магии запечённого атласа.
inline bool IsSerializedSpriteAtlas(const void* data, std::size_t size) {
    return data && size >= sizeof(FsaHeader) && std::memcmp(data, kFsaBinaryMagic, 4) == 0;
}

inline bool ReadSpriteAtlasData(const void* data, std::size_t size, SpriteAtlasData& out,
                                std::string* error = nullptr) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedSpriteAtlas(data, size)) return fail("not a cooked sprite atlas (no F2DA header)");
    const auto* p = static_cast<const uint8_t*>(data);
    FsaHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.version != kFsaBinaryVersion) return fail("unsupported .fsa version - re-cook the atlas");
    const uint64_t entriesEnd = sizeof(FsaHeader) + uint64_t(h.spriteCount) * sizeof(FsaSpriteEntry);
    if (entriesEnd > size) return fail("sprite entries out of bounds");
    if (h.stringPoolOffset > size || h.stringPoolSize > size - h.stringPoolOffset)
        return fail("string pool out of bounds");
    const char* pool = reinterpret_cast<const char*>(p + h.stringPoolOffset);
    auto inPool = [&](uint32_t offset, uint32_t length) {
        return uint64_t(offset) + length <= h.stringPoolSize;
    };
    if (!inPool(h.texturePathOffset, h.texturePathLen)) return fail("texture path out of the string pool");

    out = SpriteAtlasData{};
    out.texturePath.assign(pool + h.texturePathOffset, h.texturePathLen);
    out.sprites.resize(h.spriteCount);
    for (uint32_t i = 0; i < h.spriteCount; ++i) {
        FsaSpriteEntry e;
        std::memcpy(&e, p + sizeof(FsaHeader) + std::size_t(i) * sizeof e, sizeof e);
        if (!inPool(e.nameOffset, e.nameLen)) return fail("sprite name out of the string pool");
        SpriteRect& s = out.sprites[i];
        s.name.assign(pool + e.nameOffset, e.nameLen);
        s.uvRect = { e.uvX, e.uvY, e.uvW, e.uvH };
        s.width  = e.pixelW;
        s.height = e.pixelH;
        s.pivot  = { e.pivotX, e.pivotY };
    }
    return out.IsValid(error);
}

// Запись (данные IsValid); пустой вектор - данные битые (причина в error).
inline std::vector<uint8_t> WriteSpriteAtlasData(const SpriteAtlasData& data, std::string* error = nullptr) {
    if (!data.IsValid(error)) return {};
    std::vector<char> pool;
    auto intern = [&](const std::string& s) {
        const auto offset = uint32_t(pool.size());
        pool.insert(pool.end(), s.begin(), s.end());
        return offset;
    };

    FsaHeader h{};
    std::memcpy(h.magic, kFsaBinaryMagic, 4);
    h.version           = kFsaBinaryVersion;
    h.spriteCount       = uint32_t(data.sprites.size());
    h.texturePathOffset = intern(data.texturePath);
    h.texturePathLen    = uint16_t(data.texturePath.size());

    std::vector<FsaSpriteEntry> entries;
    entries.reserve(data.sprites.size());
    for (const auto& s : data.sprites) {
        FsaSpriteEntry e{};
        e.nameOffset = intern(s.name);
        e.nameLen    = uint16_t(s.name.size());
        e.uvX = s.uvRect.x;     e.uvY = s.uvRect.y;
        e.uvW = s.uvRect.width; e.uvH = s.uvRect.height;
        e.pixelW = s.width;
        e.pixelH = s.height;
        e.pivotX = s.pivot.x;
        e.pivotY = s.pivot.y;
        entries.push_back(e);
    }
    const std::size_t entriesBytes = entries.size() * sizeof(FsaSpriteEntry);
    h.stringPoolOffset = sizeof(FsaHeader) + entriesBytes;
    h.stringPoolSize   = uint32_t(pool.size());

    std::vector<uint8_t> out(sizeof(FsaHeader) + entriesBytes + pool.size());
    std::memcpy(out.data(), &h, sizeof h);
    if (entriesBytes) std::memcpy(out.data() + sizeof h, entries.data(), entriesBytes);
    if (!pool.empty()) std::memcpy(out.data() + sizeof h + entriesBytes, pool.data(), pool.size());
    return out;
}

} // namespace Fire2D::IO
