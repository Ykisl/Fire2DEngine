#include "Fire2D/Animation/TweenManager.h"

#include "Fire2D/Animation/SequenceImpl.h"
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

void TweenManager::Detach(const std::shared_ptr<TweenImpl>& impl) {
    if (!impl) return;
    m_Tweens.erase(std::remove(m_Tweens.begin(), m_Tweens.end(), impl),
                    m_Tweens.end());
}

void TweenManager::SubmitSequence(std::shared_ptr<SequenceImpl> seq) {
    if (!seq) return;
    m_Sequences.push_back(std::move(seq));
}

void TweenManager::Tick(float dt) {
    // Drain в копию - пользовательские callback'и могут добавить новые
    // tween'ы или Kill существующие. Iterate по snapshot.
    auto snapshot = m_Tweens;
    for (auto& impl : snapshot) {
        TickOne(*impl, dt);
    }
    m_Tweens.erase(
        std::remove_if(m_Tweens.begin(), m_Tweens.end(),
            [](const std::shared_ptr<TweenImpl>& t) {
                return t->state == TweenState::Completed ||
                       t->state == TweenState::Killed;
            }),
        m_Tweens.end());

    // Sequences тикаются отдельно - у них своё child-driving поведение.
    auto seqSnapshot = m_Sequences;
    for (auto& seq : seqSnapshot) {
        TickSequence(*seq, dt);
    }
    m_Sequences.erase(
        std::remove_if(m_Sequences.begin(), m_Sequences.end(),
            [](const std::shared_ptr<SequenceImpl>& s) {
                return s->state == TweenState::Completed ||
                       s->state == TweenState::Killed;
            }),
        m_Sequences.end());
}

void TweenManager::KillAll() {
    for (auto& t : m_Tweens) {
        if (t->state == TweenState::Playing || t->state == TweenState::Paused) {
            t->state = TweenState::Killed;
            if (t->onKill) t->onKill();
        }
    }
    m_Tweens.clear();

    for (auto& s : m_Sequences) {
        if (s->state == TweenState::Playing || s->state == TweenState::Paused) {
            s->state = TweenState::Killed;
            if (s->onKill) s->onKill();
        }
    }
    m_Sequences.clear();
}

void TweenManager::TickOne(TweenImpl& t, float dt) {
    // 0. State checks.
    if (t.state == TweenState::Completed || t.state == TweenState::Killed) return;

    // 1. Lifetime - если owner мёртв, kill.
    if (t.owner && !t.owner->alive) {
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

// --- Sequence ticking ------------------------------------------------------

namespace {

// Применяет одну step за текущий elapsed seq-time. Использует state в step:
//   step.fired - для callback'ов: уже выстрелил
//   step.childDone - для child: уже apply'нул финальное значение и onComplete
void ApplyStep(SequenceStep& step, float seqTime) {
    if (step.child) {
        // Child tween.
        const float childTime = seqTime - step.startTime;
        if (childTime < 0.0f) {
            // Ещё не стартовал. Если перешагнули обратно - reset.
            if (step.childDone) {
                step.childDone = false;
            }
            return;
        }
        if (childTime >= step.duration) {
            // Достигли конца. Apply final + onComplete один раз.
            if (!step.childDone) {
                const float easedT = ApplyEasing(step.child->easing, 1.0f);
                if (step.child->apply)      step.child->apply(easedT);
                if (step.child->onUpdate)   step.child->onUpdate(easedT);
                if (step.child->onComplete) step.child->onComplete();
                step.childDone = true;
            }
            return;
        }
        // В середине - apply с eased t.
        step.childDone = false; // re-enter возможен из loops
        const float linearT = step.duration > 0.0f ? childTime / step.duration : 1.0f;
        const float easedT  = ApplyEasing(step.child->easing, linearT);
        if (step.child->apply)    step.child->apply(easedT);
        if (step.child->onUpdate) step.child->onUpdate(easedT);
    } else {
        // Callback step (или pure interval - без callback).
        if (step.callback && !step.fired && seqTime >= step.startTime) {
            step.callback();
            step.fired = true;
        }
    }
}

void ResetSteps(SequenceImpl& s) {
    for (auto& step : s.steps) {
        step.fired = false;
        step.childDone = false;
        // Сброс lazy start-снимка: следующая итерация sequence'а должна
        // снять текущее значение target'а на первом apply'е, иначе
        // multi-stage scenarios на одном свойстве дадут instant-snap.
        if (step.child && step.child->resetLazy) step.child->resetLazy();
    }
}

} // namespace

void TweenManager::TickSequence(SequenceImpl& s, float dt) {
    if (s.state == TweenState::Completed || s.state == TweenState::Killed) return;

    // Объект одного из tween'ов уничтожен - kill всю sequence (как DOTween): иначе
    // apply писал бы в освобождённую память (target'ы tween'ов - голые ссылки).
    for (const auto& step : s.steps) {
        if (step.child && step.child->owner && !step.child->owner->alive) {
            s.state = TweenState::Killed;
            if (s.onKill) s.onKill();
            return;
        }
    }
    if (s.state == TweenState::Paused) return;

    // Delay.
    if (s.delayElapsed < s.delay) {
        s.delayElapsed += dt;
        if (s.delayElapsed < s.delay) return;
        dt = s.delayElapsed - s.delay;
    }

    s.elapsed += dt;

    if (s.totalDuration <= 0.0f) {
        // Пустая Sequence (только мгновенные callback'и) - выстреливаем всё и завершаемся.
        for (auto& step : s.steps) ApplyStep(step, 0.0f);
        if (s.onComplete) s.onComplete();
        s.state = TweenState::Completed;
        return;
    }

    bool atEnd = false;
    if (s.elapsed >= s.totalDuration) {
        atEnd = true;
        s.elapsed = s.totalDuration;
    }

    // Apply steps в текущем времени.
    for (auto& step : s.steps) ApplyStep(step, s.elapsed);

    if (atEnd) {
        const bool infinite = (s.loops < 0);
        if (!infinite && s.loopsRemaining <= 0) {
            if (s.onComplete) s.onComplete();
            s.state = TweenState::Completed;
            return;
        }
        // Loop restart (Yoyo для Sequence в v1 не support'ится - children
        // не reverse-aware, выглядит сломанно. Используем Restart для обоих).
        ResetSteps(s);
        s.elapsed = 0.0f;
        if (!infinite) --s.loopsRemaining;
    }
}

} // namespace Fire2D::Animation
