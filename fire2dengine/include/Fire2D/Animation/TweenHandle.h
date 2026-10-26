#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/Easing.h"
#include "Fire2D/Animation/TweenImpl.h"
#include "Fire2D/Animation/TweenLoopType.h"

#include <functional>
#include <memory>

namespace Fire2D {
class GameObject;
}

namespace Fire2D::Animation {

// Публичный handle на запущенный tween. Возвращается factory'ями
// (Tween::Move, Tween::Color и т.д.). Все методы - chainable
// (возвращают *this), как у DOTween.
//
// Handle можно discard'ить - tween продолжит тикать в TweenManager до
// completion и удалится сам. Сохранять handle нужно только если хочется
// Pause/Resume/Kill позже.
class FIRE2D_EXPORT TweenHandle {
public:
    TweenHandle() = default;
    explicit TweenHandle(std::shared_ptr<TweenImpl> impl) : m_Impl(std::move(impl)) {}

    // --- Chained config (валидно вызывать только пока tween не Completed) ---
    TweenHandle& SetEase   (Easing e);
    TweenHandle& SetDelay  (float seconds);
    // loops: -1 = infinite, 0/1 = no loop, N = повторить N-1 раз после initial run.
    TweenHandle& SetLoops  (int loops, TweenLoopType type = TweenLoopType::Restart);

    // --- Lifetime binding ---
    // Если go удалён (IsAlive() == false) → tween auto-kill (включая onKill).
    // Полезно для UI-эффектов: tween не пытается обращаться к удалённому target.
    TweenHandle& SetOwner  (GameObject* go);

    // --- Callbacks ---
    TweenHandle& OnComplete(std::function<void()> cb);
    TweenHandle& OnUpdate  (std::function<void(float t)> cb);
    TweenHandle& OnKill    (std::function<void()> cb);

    // --- State control ---
    void Pause();
    void Resume();
    // Прерывает tween НЕМЕДЛЕННО. onKill вызывается. onComplete НЕ вызывается.
    // Apply финального значения не делается.
    void Kill();

    // True если tween ещё в TweenManager-списке и не Killed/Completed.
    bool IsActive() const;
    // True если tween существует в любом state (включая Killed/Completed).
    bool IsValid()  const { return static_cast<bool>(m_Impl); }

    // Изъять impl из TweenManager-управления (БЕЗ выстрела onKill).
    // Возвращает shared_ptr<TweenImpl>. Используется Sequence: он забирает
    // children из manager'а и тикает их сам. Состояние impl остаётся
    // Playing; нужно понизить через caller если нужно.
    std::shared_ptr<TweenImpl> Detach();

private:
    std::shared_ptr<TweenImpl> m_Impl;
};

} // namespace Fire2D::Animation
