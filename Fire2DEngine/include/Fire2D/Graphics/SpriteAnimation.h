#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AnimationLoopMode.h"
#include "Fire2D/Graphics/SpriteAnimationFrame.h"

#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace Fire2D::Graphics {

// SpriteAnimation — последовательность frame'ов (имя sprite + duration) +
// поведение конца (Once/Loop/PingPong).
//
// Sprite'ы резолвятся через global registry в runtime (Assets::GetSprite).
// Sprite не обязан быть в кэше во время создания SpriteAnimation —
// SpriteAnimator делает lookup при каждом swap'е frame'а.
//
// Создание (code-only в v1):
//   auto anim = Graphics::SpriteAnimation::FromNames(
//       { "player_run_01", "player_run_02", "player_run_03", "player_run_04" },
//       /*fps=*/12.0f,
//       AnimationLoopMode::Loop);
//
// Используется через SpriteAnimator Component:
//   gameObject->AddComponent<SpriteAnimator>()->Play(anim);
class FIRE2D_EXPORT SpriteAnimation {
public:
    std::vector<SpriteAnimationFrame> frames;
    AnimationLoopMode                  loopMode = AnimationLoopMode::Loop;

    // Все frame'ы получают одинаковый duration = 1/fps. По умолчанию
    // Loop — самый частый случай.
    static std::shared_ptr<SpriteAnimation> FromNames(
        std::initializer_list<std::string> names,
        float                              fps      = 12.0f,
        AnimationLoopMode                  loopMode = AnimationLoopMode::Loop);

    // Per-frame durations — если нужны разные.
    static std::shared_ptr<SpriteAnimation> FromFrames(
        std::vector<SpriteAnimationFrame>  frames,
        AnimationLoopMode                  loopMode = AnimationLoopMode::Loop);

    // Total duration в секундах = sum(frame.duration). 0 если frames пуст.
    float Duration() const;
};

} // namespace Fire2D::Graphics
