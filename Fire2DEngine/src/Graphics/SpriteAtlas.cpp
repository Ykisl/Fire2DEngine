#include "Fire2D/Graphics/SpriteAtlas.h"

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/SpriteAtlas/Fsa.h"
#include "Fire2D/IO/SpriteAtlas/FsaHeader.h"
#include "Fire2D/IO/SpriteAtlas/FsaSpriteEntry.h"

#include <cstring>
#include <string>

namespace Fire2D::Graphics {

std::shared_ptr<SpriteAtlas> SpriteAtlas::FromMemory(const void* data, std::size_t size) {
    if (size < sizeof(IO::FsaHeader)) {
        FIRE2D_ERROR("SpriteAtlas: blob too small for header");
        return nullptr;
    }

    IO::FsaHeader header{};
    std::memcpy(&header, data, sizeof(header));

    if (std::memcmp(header.magic, IO::kFsaBinaryMagic, 4) != 0) {
        FIRE2D_ERROR("SpriteAtlas: bad magic (expected F2DA)");
        return nullptr;
    }
    if (header.version != IO::kFsaBinaryVersion) {
        FIRE2D_ERROR(std::string("SpriteAtlas: unsupported version ") +
                     std::to_string(header.version));
        return nullptr;
    }

    const uint64_t entriesOff  = sizeof(IO::FsaHeader);
    const uint64_t entriesSize = uint64_t(header.spriteCount) * sizeof(IO::FsaSpriteEntry);
    const uint64_t poolEnd     = header.stringPoolOffset + header.stringPoolSize;
    if (entriesOff + entriesSize > size || poolEnd > size) {
        FIRE2D_ERROR("SpriteAtlas: header offsets out of bounds");
        return nullptr;
    }

    const char* pool = reinterpret_cast<const char*>(data) + header.stringPoolOffset;

    // Загружаем atlas texture — texture path лежит в pool как plain stem
    // (например "ui_atlas"). AssetManager сам разрулит fres://.
    std::string texturePath(pool + header.texturePathOffset, header.texturePathLen);
    if (texturePath.empty()) {
        FIRE2D_ERROR("SpriteAtlas: empty texture path in header");
        return nullptr;
    }
    // Префиксируем "fres://" если в path его нет (упрощает Atlas tool —
    // он может писать просто stem'ы).
    const std::string textureUri = (texturePath.rfind("fres://", 0) == 0)
        ? texturePath
        : ("fres://" + texturePath);

    auto* mgr = Assets::Current();
    if (!mgr) {
        FIRE2D_ERROR("SpriteAtlas: no current AssetManager");
        return nullptr;
    }
    auto tex = mgr->LoadTexture(textureUri);
    if (!tex) {
        FIRE2D_ERROR(std::string("SpriteAtlas: cannot load atlas texture ") + textureUri);
        return nullptr;
    }

    auto atlas = std::shared_ptr<SpriteAtlas>(new SpriteAtlas());
    atlas->m_Texture = tex;
    atlas->m_Sprites.reserve(header.spriteCount);

    for (uint32_t i = 0; i < header.spriteCount; ++i) {
        IO::FsaSpriteEntry e{};
        std::memcpy(&e,
                    reinterpret_cast<const uint8_t*>(data) + entriesOff + i * sizeof(IO::FsaSpriteEntry),
                    sizeof(e));

        std::string name(pool + e.nameOffset, e.nameLen);
        AtlasSprite s;
        s.texture   = tex;
        s.uvRect    = { e.uvX, e.uvY, e.uvW, e.uvH };
        s.pixelSize = { float(e.pixelW), float(e.pixelH) };
        s.pivot     = { e.pivotX, e.pivotY };
        atlas->m_Sprites.emplace(std::move(name), s);
    }

    return atlas;
}

const AtlasSprite* SpriteAtlas::GetSprite(std::string_view name) const {
    auto it = m_Sprites.find(std::string(name));
    return it != m_Sprites.end() ? &it->second : nullptr;
}

} // namespace Fire2D::Graphics
