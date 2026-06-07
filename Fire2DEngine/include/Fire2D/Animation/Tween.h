#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"

namespace Fire2D {
class GameObject;
class Image;
class SpriteRenderer;
}

namespace Fire2D::Animation::Tween {

// Factory functions для типичных tween'ов. Все возвращают chainable
// TweenHandle — .SetEase/.SetLoops/.OnComplete/etc.
//
// Owner для lifetime: factories с GameObject/Component автоматически
// SetOwner — tween auto-killed если объект destroyed. Для ValueTo
// owner = nullptr; вызывающий сам отвечает за lifetime ссылочной
// переменной (capture by reference).

// Transform.
FIRE2D_EXPORT TweenHandle Move    (GameObject& go, Math::Vec2 target,    float duration);
FIRE2D_EXPORT TweenHandle Scale   (GameObject& go, Math::Vec2 targetXY,  float duration);
FIRE2D_EXPORT TweenHandle Rotate  (GameObject& go, float      targetRad, float duration);

// UI Image.
FIRE2D_EXPORT TweenHandle Color   (Image& img,     Math::Vec4 targetRGBA,float duration);
FIRE2D_EXPORT TweenHandle Fade    (Image& img,     float      targetA,   float duration);

// SpriteRenderer.
FIRE2D_EXPORT TweenHandle ColorSR (SpriteRenderer& sr, Math::Vec4 targetRGBA, float duration);
FIRE2D_EXPORT TweenHandle FadeSR  (SpriteRenderer& sr, float      targetA,    float duration);

// Generic float-to (без owner; вызывающий гарантирует lifetime).
FIRE2D_EXPORT TweenHandle ValueTo (float& value, float target, float duration);

} // namespace Fire2D::Animation::Tween
