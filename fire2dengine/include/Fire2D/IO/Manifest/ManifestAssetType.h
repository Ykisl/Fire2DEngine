#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Тип ассета в ManifestEntry. Определяет какой Assets::Load* вызывается
// при preload'е. Новые типы добавляются как новые значения enum - старые
// .manifest продолжат читаться (unknown тип просто скипается с warning'ом).
enum class ManifestAssetType : uint16_t {
    Unknown     = 0,
    Texture     = 1,   // Assets::LoadTexture
    Font        = 2,   // Assets::LoadFont (pixelSize из entry)
    Audio       = 3,   // Assets::LoadAudioClip
    Shader      = 4,   // Assets::LoadShader
    // Raw bytes (например JSON config) пока не имеют типизированного
    // loader'а в AssetManager - оставлено для будущего.
    Raw         = 5,
    SpriteAtlas = 6,   // Assets::LoadSpriteAtlas (.fsa + связанная texture)
    Sprite      = 7,   // Assets::LoadSprite (.fspr + связанная texture)
    Model       = 8,   // Assets::LoadModel (.fmesh + материалы + текстуры)
};

} // namespace Fire2D::IO
