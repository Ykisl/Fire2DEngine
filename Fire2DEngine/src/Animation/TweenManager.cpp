#include "Fire2D/Animation/TweenManager.h"

#include "Fire2D/Scene/GameObject.h"

#include <algorithm>

namespace Fire2D::Animation {

TweenManager& TweenManager::Instance() {
    static TweenManager instance;
    return instance;
}

TweenHandle TweenManager::Submit(std::shared_ptr<TweenImpl> impl) {
    if (!impl) return TweenHandle{};
    m_Tweens.push_back(impl);
    return TweenHandle{ impl };
}

void TweenManager::Tick(float dt) {
    // Drain в копию — пользовательские callback'и могут добавить новые
    // tween'ы или Kill существующие. Iterate по snapshot.
    auto snapshot = m_Tweens;
    for (auto& impl : snapshot) {
        TickOne(*impl, dt);
    }

    // Удаляем completed/killed. onKill уже отстрелял в TickOne.
    m_Tweens.erase(
        std::remove_if(m_Tweens.begin(), m_Tweens.end(),
            [](const std::shared_ptr<TweenImpl>& t) {
                return t->state == TweenState::Completed ||
                       t->state == TweenState::Killed;
            }),
        m_Tweens.end());
}

void TweenManager::KillAll() {
    for (auto& t : m_Tweens) {
        if (t->state == TweenState::Playing || t->state == TweenState::Paused) {
            t->state = TweenState::Killed;
            if (t->onKill) t->onKill();
        }
    }
    m_Tweens.clear();
}

void TweenManager::TickOne(TweenImpl& t, float dt) {
    // 0. State checks.
    if (t.state == TweenState::Completed || t.state == TweenState::Killed) return;

    // 1. Lifetime — если owner мёртв, kill.
    if (t.owner && !t.owner->IsAlive()) {
        t.state = TweenState::Killed;
        if (t.onKill) t.onKill();
        return;
    }

    if (t.state == TweenState::Paused) return;

    // 2. Delay.
    if (t.delayElapsed < t.delay) {
        t.delayElapsed += dt;
        if (t.delayElapsed < t.delay) return;
        dt = t.delayElapsed - t.delay; // overshoot применяется к main time
    }

    // 3. Advance.
    t.elapsed += dt;
    if (t.duration <= 0.0f) {
        // Zero-duration tween → сразу snap to end и complete.
        if (t.apply) t.apply(1.0f);
        if (t.onComplete) t.onComplete();
        t.state = TweenState::Completed;
        return;
    }

    // 4. Compute progress.
    bool atEnd = false;
    if (t.elapsed >= t.duration) {
        atEnd = true;
        t.elapsed = t.duration;
    }
    float linearT = t.elapsed / t.duration;

    // Yoyo: direction=-1 → invert (1 - linearT).
    if (t.direction < 0) linearT = 1.0f - linearT;

    const float easedT = ApplyEasing(t.easing, linearT);
    if (t.apply) t.apply(easedT);
    if (t.onUpdate) t.onUpdate(easedT);

    // 5. End-of-cycle.
    if (atEnd) {
        const bool infinite = (t.loops < 0);
        if (!infinite && t.loopsRemaining <= 0) {
            // Полная завершённость.
            if (t.onComplete) t.onComplete();
            t.state = TweenState::Completed;
            return;
        }

        // Идём в следующий цикл.
        if (t.loopType == TweenLoopType::Yoyo) {
            t.direction = -t.direction;
        }
        // Restart: reset elapsed, direction = 1 (no flip).
        t.elapsed = 0.0f;
        if (!infinite) --t.loopsRemaining;
    }
}

} // namespace Fire2D::Animation
