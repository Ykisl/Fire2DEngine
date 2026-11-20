#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/AnimatorState.h"
#include "Fire2D/Scene/AnimatorTransition.h"
#include "Fire2D/Scene/Component.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Fire2D {

class SpriteAnimator;

// Animator - Unity-style state machine для управления sprite-анимациями.
// Состоит из States (каждый ссылается на SpriteAnimation) и Transitions
// (условные переходы между states). Драйверит sibling SpriteAnimator -
// при смене state вызывает SpriteAnimator::Play(newAnimation).
//
// Parameters (Float / Bool / Int / Trigger) - типизированные значения,
// которые читают предикаты transition. Trigger - auto-reset bool:
// SetTrigger(name) → следующий transition consume'ит → sбрасывается в false.
//
// Lifecycle:
//   OnStart: cache sibling SpriteAnimator, enter default state.
//   OnUpdate: tick state time → eval transitions → если condition выполнен,
//             EnterState(target). Любой transition consume'ит все triggers.
//
// Пример:
//   auto* anim = go->AddComponent<SpriteAnimator>();  // обязательно
//   auto* fsm  = go->AddComponent<Animator>();
//   fsm->AddState("idle", idleClip);
//   fsm->AddState("walk", walkClip);
//   fsm->SetDefaultState("idle");
//   fsm->AddTransition("idle", "walk",
//       [](const Animator& a) { return a.GetFloat("speed") > 0.1f; });
//   fsm->AddTransition("walk", "idle",
//       [](const Animator& a) { return a.GetFloat("speed") <= 0.1f; });
//   // ... в OnUpdate игры:
//   fsm->SetFloat("speed", std::abs(velocity.x));
class FIRE2D_EXPORT Animator : public Component {
public:
    // Один на объект: ведёт соседний SpriteAnimator (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = Animator;

    using ConditionFn = std::function<bool(const Animator&)>;

    // --- States -------------------------------------------------------------
    void AddState(std::string name,
                  std::shared_ptr<const Graphics::SpriteAnimation> animation);
    void SetDefaultState(std::string name) { m_DefaultState = std::move(name); }

    // Колбэки на enter / exit конкретного state (optional).
    void SetOnEnter(const std::string& stateName, std::function<void()> fn);
    void SetOnExit (const std::string& stateName, std::function<void()> fn);

    // --- Transitions --------------------------------------------------------
    // from = "" → any-state transition (срабатывает из любого state'а).
    // condition = nullptr → "always" (типично с hasExitTime).
    void AddTransition(std::string from, std::string to,
                       std::function<bool(const Animator&)> condition);
    void AddTransitionAfter(std::string from, std::string to,
                             float exitTime01);  // ждёт пока state отыграет exitTime01

    // --- Parameters ---------------------------------------------------------
    void SetFloat  (std::string name, float v) { m_Floats[std::move(name)] = v; }
    void SetBool   (std::string name, bool  v) { m_Bools [std::move(name)] = v; }
    void SetInt    (std::string name, int   v) { m_Ints  [std::move(name)] = v; }
    // Trigger - auto-reset bool, sбрасывается после первого fired transition.
    void SetTrigger(std::string name) { m_Triggers.insert(std::move(name)); }
    void ResetTrigger(const std::string& name) { m_Triggers.erase(name); }

    float GetFloat  (const std::string& name) const;
    bool  GetBool   (const std::string& name) const;
    int   GetInt    (const std::string& name) const;
    bool  GetTrigger(const std::string& name) const { return m_Triggers.count(name) > 0; }

    // --- Runtime control ----------------------------------------------------
    // Принудительно перейти в state без проверки transitions.
    void Play(const std::string& stateName);

    const std::string& CurrentState() const { return m_CurrentState; }
    float              StateTime()    const { return m_StateTime; }

    // --- Component lifecycle ------------------------------------------------
    void OnStart()          override;
    void OnUpdate(float dt) override;

private:
    bool EvalTransitions();
    void EnterState(const std::string& stateName);
    float CurrentStateDuration() const;

    std::unordered_map<std::string, AnimatorState> m_States;
    std::vector<AnimatorTransition>                 m_Transitions;

    std::unordered_map<std::string, float>          m_Floats;
    std::unordered_map<std::string, bool>           m_Bools;
    std::unordered_map<std::string, int>            m_Ints;
    std::unordered_set<std::string>                 m_Triggers;

    std::string     m_DefaultState;
    std::string     m_CurrentState;
    float           m_StateTime = 0.0f;
    SpriteAnimator* m_Player    = nullptr;  // cached в OnStart
};

} // namespace Fire2D
