#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AnimationLoopMode.h"
#include "Fire2D/Graphics/SpriteAnimation.h"
#include "Fire2D/Scene/Component.h"

#include <functional>
#include <memory>

namespace Fire2D {

namespace UI { class Image; }
class SpriteRenderer;

// SpriteAnimator - компонент, проигрывающий SpriteAnimation на sibling
// Image (UI) ИЛИ SpriteRenderer (world). Auto-detect'ит target по
// GetComponent<>() при первом OnUpdate'е.
//
// Каждый кадр:
//   1. Если playing - advance time (с учётом speed).
//   2. Compute current frame index (по loopMode).
//   3. Если frame изменился - Assets::GetSprite(name) → SetSprite на target.
//
// Использование:
//   auto anim = Graphics::SpriteAnimation::FromNames(
//       {"run_01","run_02","run_03","run_04"}, 12.0f);
//   auto* sa = gameObject->AddComponent<SpriteAnimator>();
//   sa->Play(anim);
//   sa->onComplete = []{ FIRE2D_INFO("Animation done"); }; // для Once
class FIRE2D_EXPORT SpriteAnimator : public Component {
public:
    // Один на объект: ведёт соседний Image / SpriteRenderer (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = SpriteAnimator;

    // Скорость воспроизведения (multiplier). 2.0 = в 2 раза быстрее,
    // 0 = пауза без потери позиции, отрицательная = реверс (TODO).
    float speed   = 1.0f;
    bool  playing = true;

    // Callback при достижении конца Once-animation'а (или каждого цикла
    // Loop/PingPong - флаг ниже). Optional.
    std::function<void()> onComplete;
    bool onCompleteEveryLoop = false;

    // Установить активную анимацию + reset cursor → frame 0.
    // animation может быть nullptr - тогда Animator no-op'ит.
    void Play(std::shared_ptr<const Graphics::SpriteAnimation> anim);

    void Pause()  { playing = false; }
    void Resume() { playing = true; }

    // Полностью stop'нуть: сброс времени, frame 0, playing=false.
    void Stop();

    // True если Once-animation проиграна до конца (для других loop-modes
    // никогда не true).
    bool IsFinished() const { return m_Finished; }

    int   CurrentFrame() const { return m_FrameIdx; }
    float ElapsedTime () const { return m_Time; }

    const std::shared_ptr<const Graphics::SpriteAnimation>& Animation() const { return m_Anim; }

    // Component lifecycle.
    void OnUpdate(float dt) override;

private:
    void TryResolveTarget();
    void ApplyFrame(int idx);

    std::shared_ptr<const Graphics::SpriteAnimation> m_Anim;
    float m_Time     = 0.0f;
    int   m_FrameIdx = 0;
    int   m_Dir      = 1;     // PingPong direction
    bool  m_Finished = false;

    // Resolved sibling - кэшируется при первом OnUpdate. Только один из
    // них non-null (Image имеет приоритет если оба).
    UI::Image*      m_Image = nullptr;
    SpriteRenderer* m_SR    = nullptr;
    bool            m_TargetResolved = false;
    bool            m_NoTargetWarned = false;
};

} // namespace Fire2D
