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

namespace Fire2D::IO {
struct SpriteAtlasData;
}

namespace Fire2D::Graphics {

// Атлас спрайтов (Unity SpriteAtlas): общая текстура + спрайты в ней. О файлах не
// знает - создаётся из данных (IO::SpriteAtlasData) и уже загруженной текстуры;
// загрузка по пути - Assets::LoadSpriteAtlas (она же грузит текстуру атласа).
//
// Один атлас - один draw call для всех спрайтов внутри него (потому что
// общая texture). Это и есть смысл атласа.
class FIRE2D_EXPORT SpriteAtlas {
public:
    // nullptr (+ лог) - нет текстуры или данные битые.
    static std::shared_ptr<SpriteAtlas> Create(const IO::SpriteAtlasData& data,
                                               std::shared_ptr<Texture> texture);

    // O(1) lookup. nullptr если не найден.
    const AtlasSprite* GetSprite(std::string_view name) const;

    std::size_t Count() const { return m_Sprites.size(); }

    // Атласная texture - shared со всеми AtlasSprite внутри.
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
