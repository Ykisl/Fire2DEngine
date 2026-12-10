#pragma once

#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"

#include <memory>
#include <string>

namespace Fire2D {

// Сериализуемый ассет спрайта: текстура, её подобласть, размер и pivot.
// Не содержит позицию, поворот или цвет конкретного объекта сцены.
struct Sprite {
    std::string name;
    std::string uri;
    std::shared_ptr<Graphics::Texture> texture;
    Math::Rect uvRect{ 0.0f, 0.0f, 1.0f, 1.0f };
    Math::Vec2 pixelSize{ 1.0f, 1.0f };
    Math::Vec2 pivot{ 0.5f, 0.5f };
    float pixelsPerUnit = 100.0f;
};

} // namespace Fire2D
