#pragma once

#include "Fire2D/Animation/Easing.h"
#include "Fire2D/Animation/TweenLoopType.h"

#include <cstdint>
#include <functional>

namespace Fire2D {
class GameObject;
}

namespace Fire2D::Animation {

// Внутреннее состояние одного tween'а. Управляется TweenManager'ом по
// shared_ptr - пользовательский TweenHandle и Manager оба держат один
// instance. Если пользователь handle отбросил - tween всё равно тикает
// (managed) и self-completes.
//
// Не включается напрямую игроком; только через TweenHandle / Tween:: factory.
enum class TweenState : uint8_t {
    Playing   = 0,
    Paused    = 1,
    Completed = 2,
    Killed    = 3,
};

struct TweenImpl {
    // Time / progress
    float       duration       = 0.0f;
    float       elapsed        = 0.0f;
    float       delay          = 0.0f;
    float       delayElapsed   = 0.0f;

    // Loop
    int           loops        = 0;   // 0 = no loop (run once); -1 = infinite
    int           loopsRemaining = 0; // counts down; -1 stays -1
    TweenLoopType loopType     = TweenLoopType::Restart;
    int           direction    = 1;   // 1 = forward, -1 = reverse (Yoyo)

    // Easing
    Easing      easing         = Easing::Linear;

    TweenState  state          = TweenState::Playing;

    // Lifetime - если owner есть И owner->IsAlive() false → tween killed
    // в начале next Tick'а. nullptr = lifetime не отслеживается.
    GameObject* owner          = nullptr;

    // apply(t) - вызывается с eased value t∈[0,1] (для Yoyo backward t
    // тоже инверсирован - apply всегда видит "progress" 0→1 от start
    // в текущем направлении).
    std::function<void(float t)>     apply;

    // Callbacks
    std::function<void()>            onComplete;
    std::function<void(float t)>     onUpdate;
    std::function<void()>            onKill;

    // Сброс lazy-захвата start значения (см. LazyStart.h). Вызывается
    // Sequence'ом на loop restart, чтобы следующая итерация sequence'а
    // снова сняла актуальное current-значение target'а. Standalone tween
    // loops это НЕ вызывают (поведение совпадает с eager: start остаётся
    // тем что было на первом apply).
    std::function<void()>            resetLazy;

    // Marker - t=1 already applied? (нужно когда Yoyo, чтобы не пропустить
    // crisp end-state перед переключением dir).
    bool finalApplied = false;
};

} // namespace Fire2D::Animation
