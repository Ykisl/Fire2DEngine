#include "Fire2D/Graphics/SpriteAnimation.h"

namespace Fire2D::Graphics {

std::shared_ptr<SpriteAnimation> SpriteAnimation::FromNames(
    std::initializer_list<std::string> names, float fps, AnimationLoopMode loopMode)
{
    auto anim = std::make_shared<SpriteAnimation>();
    anim->loopMode = loopMode;
    const float dt = fps > 0 ? (1.0f / fps) : 0.1f;
    anim->frames.reserve(names.size());
    for (const auto& n : names) {
        anim->frames.push_back({ n, dt });
    }
    return anim;
}

std::shared_ptr<SpriteAnimation> SpriteAnimation::FromFrames(
    std::vector<SpriteAnimationFrame> frames, AnimationLoopMode loopMode)
{
    auto anim = std::make_shared<SpriteAnimation>();
    anim->loopMode = loopMode;
    anim->frames   = std::move(frames);
    return anim;
}

float SpriteAnimation::Duration() const {
    float sum = 0.0f;
    for (const auto& f : frames) sum += f.duration;
    return sum;
}

} // namespace Fire2D::Graphics
