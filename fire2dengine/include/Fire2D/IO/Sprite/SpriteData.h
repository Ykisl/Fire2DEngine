#pragma once

#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Rect.h"
#include <cmath>

#include <cstdint>
#include <string>

// Отдельный спрайт на CPU - то, что хранит ассет спрайта вне атласа (большой фон,
// босс): имя, своя текстура целиком, размер и pivot. Её читает IO::ReadSpriteData и
// пишет импортёр (Fire2DSpritec, IO::WriteSpriteData); Assets::LoadSprite
// регистрирует из неё спрайт.

namespace Fire2D::IO {

struct SpriteData {
    std::string name;          // имя в реестре спрайтов (Assets::GetSprite)
    // Текстура - как записал импортёр (stem "<name>_image", без fres://;
    // Assets::LoadSprite добавляет префикс сам).
    std::string texturePath;
    uint32_t    width  = 0;    // пикселей текстуры
    uint32_t    height = 0;
    Math::Vec2  pivot  { 0.5f, 0.5f };   // 0..1, y вверх

    Math::Rect uvRect{0,0,1,1};
    float pixelsPerUnit = 100.0f;

    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const char* why) {
            if (error) *error = why;
            return false;
        };
        if (!std::isfinite(pixelsPerUnit) || pixelsPerUnit<=0 || !std::isfinite(pivot.x) ||
            !std::isfinite(pivot.y) || !(uvRect.x>=0 && uvRect.y>=0 && uvRect.width>0 &&
            uvRect.height>0 && uvRect.Right()<=1.000001f && uvRect.Top()<=1.000001f))
            return fail("invalid sprite region, pivot or scale");
        if (name.empty() || texturePath.empty())              return fail("sprite without a name or texture path");
        if (name.size() > 0xFFFFu || texturePath.size() > 0xFFFFu) return fail("sprite name or texture path is too long");
        return true;
    }
};

} // namespace Fire2D::IO
