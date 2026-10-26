#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Поведение SpriteAnimation на конце последовательности кадров.
//   Once     - проиграть один раз, остановиться на последнем frame.
//              SpriteAnimator::IsFinished() станет true → onComplete callback.
//   Loop     - циклически с начала (frames[0] после frames[N-1]).
//   PingPong - после последнего идти обратно к первому, потом снова вперёд.
enum class AnimationLoopMode : uint8_t {
    Once     = 0,
    Loop     = 1,
    PingPong = 2,
};

} // namespace Fire2D::Graphics
