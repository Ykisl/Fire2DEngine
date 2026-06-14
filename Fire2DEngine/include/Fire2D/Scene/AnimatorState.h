#pragma once

#include "Fire2D/Graphics/SpriteAnimation.h"

#include <functional>
#include <memory>
#include <string>

namespace Fire2D {

// AnimatorState - узел state-machine'а Animator'а. Хранит ссылку на
// SpriteAnimation, которая будет проигрываться когда state активен.
// Optional OnEnter/OnExit callbacks для side-effects (SFX, particles).
struct AnimatorState {
    std::string                                       name;
    std::shared_ptr<const Graphics::SpriteAnimation>  animation;
    std::function<void()>                             onEnter;   // optional
    std::function<void()>                             onExit;    // optional
};

} // namespace Fire2D
