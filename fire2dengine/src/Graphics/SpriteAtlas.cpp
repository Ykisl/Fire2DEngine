#include "Fire2D/Graphics/SpriteAtlas.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Sprite/SpriteAtlasData.h"

#include <string>

namespace Fire2D::Graphics {

std::shared_ptr<SpriteAtlas> SpriteAtlas::Create(const IO::SpriteAtlasData& data,
                                                 std::shared_ptr<Texture> texture) {
    std::string why;
    if (!data.IsValid(&why)) {
        FIRE2D_ERROR("SpriteAtlas::Create: " + why);
        return nullptr;
    }
    if (!texture) {
        FIRE2D_ERROR("SpriteAtlas::Create: no texture for atlas " + data.texturePath);
        return nullptr;
    }
    auto atlas = std::shared_ptr<SpriteAtlas>(new SpriteAtlas());
    atlas->m_Texture = std::move(texture);
    atlas->m_Sprites.reserve(data.sprites.size());
    for (const auto& r : data.sprites) {
        AtlasSprite s;
        s.texture   = atlas->m_Texture;
        s.uvRect    = r.uvRect;
        s.pixelSize = { float(r.width), float(r.height) };
        s.pivot     = r.pivot;
        atlas->m_Sprites.emplace(r.name, std::move(s));
    }
    return atlas;
}

const AtlasSprite* SpriteAtlas::GetSprite(std::string_view name) const {
    auto it = m_Sprites.find(std::string(name));
    return it != m_Sprites.end() ? &it->second : nullptr;
}

} // namespace Fire2D::Graphics
