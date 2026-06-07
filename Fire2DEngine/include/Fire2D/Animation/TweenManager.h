#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Animation/TweenImpl.h"

#include <memory>
#include <vector>

namespace Fire2D::Animation {

// Singleton-менеджер активных tween'ов. Application::Frame тикает его
// каждый кадр перед Scene::Update. TweenManager хранит shared_ptr на
// TweenImpl'ы — если пользователь handle отбросил, tween всё равно живёт
// и продвигается до завершения.
class FIRE2D_EXPORT TweenManager {
public:
    static TweenManager& Instance();

    // Submit pre-built TweenImpl в активный список. Factory'и в
    // Animation/Tween.h создают impl со всеми полями (duration, apply, owner)
    // и вызывают Submit — возвращается TweenHandle на тот же impl.
    TweenHandle Submit(std::shared_ptr<TweenImpl> impl);

    // Advance всех активных tween'ов. Вызывается Application'ом каждый кадр.
    void Tick(float dt);

    // Прервать все активные — onKill выстрелит у каждого. Используется при
    // смене сцены / shutdown.
    void KillAll();

    std::size_t ActiveCount() const { return m_Tweens.size(); }

private:
    TweenManager() = default;
    ~TweenManager() = default;
    TweenManager(const TweenManager&)            = delete;
    TweenManager& operator=(const TweenManager&) = delete;

    void TickOne(TweenImpl& t, float dt);

    std::vector<std::shared_ptr<TweenImpl>> m_Tweens;
};

} // namespace Fire2D::Animation
