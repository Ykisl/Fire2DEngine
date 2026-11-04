#pragma once

#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"

#include <memory>

namespace Fire2D::Graphics {

// Описание одного спрайта внутри SpriteAtlas. info-only тип: содержит
// ссылку на atlas texture + UV-rect внутри неё + размер в пикселях +
// pivot. Не путать с `Graphics::Sprite` (render-instance struct с
// position/rotation/color).
//
// Использование с UI:
//   const auto* spr = atlas->GetSprite("button");
//   image->SetSprite(*spr);   // image.texture = spr->texture; image.uvRect = spr->uvRect
//
// Использование с SpriteRenderer:
//   sr->texture = spr->texture;
//   sr->uvRect  = spr->uvRect;
struct AtlasSprite {
    std::shared_ptr<Texture> texture;  // shared с atlas → keep texture alive
    Math::Rect               uvRect    { 0.0f, 0.0f, 1.0f, 1.0f }; // 0..1, top-down, как PNG: (0,0) - левый ВЕРХНИЙ угол картинки
    Math::Vec2               pixelSize { 1.0f, 1.0f };             // ширина/высота в pixels
    Math::Vec2               pivot     { 0.5f, 0.5f };             // 0..1 normalized
};

} // namespace Fire2D::Graphics
