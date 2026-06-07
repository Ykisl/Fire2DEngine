#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/SequenceHandle.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D {
class GameObject;
class Image;
class RectTransform;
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

// UI Image. Параметр quotably `Fire2D::Color` — внутри namespace ::Tween
// функция Color() прячет одноимённую struct, поэтому qualify обязательно.
FIRE2D_EXPORT TweenHandle Color   (Image& img,     Fire2D::Color targetRGBA, float duration);
FIRE2D_EXPORT TweenHandle Fade    (Image& img,     float         targetA,    float duration);

// SpriteRenderer.
FIRE2D_EXPORT TweenHandle ColorSR (SpriteRenderer& sr, Fire2D::Color targetRGBA, float duration);
FIRE2D_EXPORT TweenHandle FadeSR  (SpriteRenderer& sr, float         targetA,    float duration);

// UI (RectTransform — для Canvas-элементов; Move/Scale на обычном Transform
// игнорируются Canvas'ом).
FIRE2D_EXPORT TweenHandle RectMove (RectTransform& rt, Math::Vec2 anchoredTarget, float duration);
FIRE2D_EXPORT TweenHandle RectScale(RectTransform& rt, Math::Vec2 targetXY,       float duration);
FIRE2D_EXPORT TweenHandle RectSize (RectTransform& rt, Math::Vec2 sizeDeltaTarget,float duration);

// Generic float-to (без owner; вызывающий гарантирует lifetime).
FIRE2D_EXPORT TweenHandle ValueTo (float& value, float target, float duration);

} // namespace Fire2D::Animation::Tween

namespace Fire2D::Animation {

// Создаёт новую пустую Sequence — затем .Append()/.Insert()/etc для
// конструирования timeline'а. Сабмитится в TweenManager сразу;
// тикается автоматически. Children из других Tween:: factory'ев
// принудительно детачатся из manager'а через Append/Insert.
//
// Пример:
//   Sequence()
//       .Append(Tween::Move(go, p1, 0.5f).SetEase(Easing::OutQuad))
//       .AppendInterval(0.2f)
//       .Append(Tween::Color(img, red, 0.3f))
//       .Insert(0.0f, Tween::Fade(other, 0.0f, 1.0f))   // parallel
//       .SetLoops(-1, TweenLoopType::Restart)
//       .OnComplete([]{ FIRE2D_INFO("done"); });
FIRE2D_EXPORT SequenceHandle Sequence();

} // namespace Fire2D::Animation
