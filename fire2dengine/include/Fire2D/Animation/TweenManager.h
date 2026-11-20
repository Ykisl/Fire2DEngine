#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Animation/TweenImpl.h"

#include <memory>
#include <vector>

namespace Fire2D::Animation {

struct SequenceImpl;  // forward - defined в SequenceImpl.h (struct: MSVC кодирует class/struct в имени символа)

// Singleton-менеджер активных tween'ов и sequence'ей. Application::Frame
// тикает его каждый кадр перед Scene::Update. Хранит shared_ptr на
// impl'ы - если пользователь handle отбросил, tween всё равно живёт
// и продвигается до завершения.
class FIRE2D_EXPORT TweenManager {
public:
    static TweenManager& Instance();

    // Submit pre-built TweenImpl в активный список. Factory'и в
    // Animation/Tween.h создают impl со всеми полями (duration, apply, owner)
    // и вызывают Submit - возвращается TweenHandle на тот же impl.
    TweenHandle Submit(std::shared_ptr<TweenImpl> impl);

    // Изъять impl из активного списка БЕЗ выстрела onKill. Используется
    // Sequence - он перенимает контроль над child tween'ами и тикает их сам.
    void Detach(const std::shared_ptr<TweenImpl>& impl);

    // Submit a SequenceImpl в активный список sequence'ей. SequenceHandle
    // factory'и (Animation::Sequence()) вызывают это.
    void SubmitSequence(std::shared_ptr<SequenceImpl> seq);

    // Advance всех активных tween'ов И sequence'ей. Вызывается Application'ом
    // каждый кадр.
    void Tick(float dt);

    // Прервать все активные - onKill выстрелит у каждого. Используется при
    // смене сцены / shutdown.
    void KillAll();

    std::size_t ActiveCount()    const { return m_Tweens.size(); }
    std::size_t SequenceCount()  const { return m_Sequences.size(); }

private:
    TweenManager() = default;
    ~TweenManager() = default;
    TweenManager(const TweenManager&)            = delete;
    TweenManager& operator=(const TweenManager&) = delete;

    void TickOne(TweenImpl& t, float dt);
    void TickSequence(SequenceImpl& s, float dt);

    std::vector<std::shared_ptr<TweenImpl>>     m_Tweens;
    std::vector<std::shared_ptr<SequenceImpl>>  m_Sequences;
};

} // namespace Fire2D::Animation
