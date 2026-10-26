#pragma once

#include <string>

namespace Fire2D::Graphics {

// Один кадр SpriteAnimation. spriteName - ключ в global sprite registry
// (Assets::GetSprite). duration - длительность кадра в секундах.
struct SpriteAnimationFrame {
    std::string spriteName;
    float       duration = 0.1f;  // 100 ms по умолчанию (= 10 fps)
};

} // namespace Fire2D::Graphics
