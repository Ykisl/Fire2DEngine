#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AtlasSprite.h"
#include "Fire2D/Graphics/Texture.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Fire2D::Graphics {

// SpriteAtlas — рантайм-обёртка над .fsa blob'ом (F2DA). Парсит mета-инфо
// о наборе спрайтов, держит shared_ptr на их общую atlas texture (загружена
// через Assets::LoadTexture(texturePath) при FromMemory).
//
// Один атлас — один draw call для всех спрайтов внутри него (потому что
// общая texture). Это и есть смысл атласа.
class FIRE2D_EXPORT SpriteAtlas {
public:
    // Парсит F2DA blob, загружает связанную atlas texture через
    // Assets::LoadTexture (texture path хранится в blob'е). На failure
    // вернёт nullptr.
    static std::shared_ptr<SpriteAtlas> FromMemory(const void* data, std::size_t size);

    // O(1) lookup. nullptr если не найден.
    const AtlasSprite* GetSprite(std::string_view name) const;

    std::size_t Count() const { return m_Sprites.size(); }

    // Атласная texture — shared со всеми AtlasSprite внутри.
    const std::shared_ptr<Texture>& AtlasTexture() const { return m_Texture; }

    // Полный набор sprite'ов внутри атласа. Используется AssetManager'ом
    // для auto-register'а в global sprite registry на LoadSpriteAtlas.
    const std::unordered_map<std::string, AtlasSprite>& Sprites() const { return m_Sprites; }

private:
    SpriteAtlas() = default;

    std::shared_ptr<Texture>                          m_Texture;
    std::unordered_map<std::string, AtlasSprite>      m_Sprites;
};

} // namespace Fire2D::Graphics
