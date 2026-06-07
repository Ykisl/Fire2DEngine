#include "Fire2D/Scene/Animator.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/SpriteAnimator.h"

namespace Fire2D {

// --- States / transitions / params construction ---

void Animator::AddState(std::string name,
                        std::shared_ptr<const Graphics::SpriteAnimation> animation)
{
    AnimatorState s;
    s.name      = name;
    s.animation = std::move(animation);
    m_States[std::move(name)] = std::move(s);
}

void Animator::SetOnEnter(const std::string& stateName, std::function<void()> fn) {
    auto it = m_States.find(stateName);
    if (it != m_States.end()) it->second.onEnter = std::move(fn);
}

void Animator::SetOnExit(const std::string& stateName, std::function<void()> fn) {
    auto it = m_States.find(stateName);
    if (it != m_States.end()) it->second.onExit = std::move(fn);
}

void Animator::AddTransition(std::string from, std::string to,
                              std::function<bool(const Animator&)> condition)
{
    m_Transitions.push_back({ std::move(from), std::move(to),
                              std::move(condition), false, 1.0f });
}

void Animator::AddTransitionAfter(std::string from, std::string to, float exitTime01) {
    m_Transitions.push_back({ std::move(from), std::move(to),
                              {}, true,
                              exitTime01 < 0.0f ? 0.0f : (exitTime01 > 1.0f ? 1.0f : exitTime01) });
}

// --- Parameter getters ---

float Animator::GetFloat(const std::string& name) const {
    auto it = m_Floats.find(name);
    return it != m_Floats.end() ? it->second : 0.0f;
}

bool Animator::GetBool(const std::string& name) const {
    auto it = m_Bools.find(name);
    return it != m_Bools.end() ? it->second : false;
}

int Animator::GetInt(const std::string& name) const {
    auto it = m_Ints.find(name);
    return it != m_Ints.end() ? it->second : 0;
}

// --- Runtime ---

void Animator::Play(const std::string& stateName) {
    EnterState(stateName);
}

float Animator::CurrentStateDuration() const {
    auto it = m_States.find(m_CurrentState);
    if (it == m_States.end() || !it->second.animation) return 0.0f;
    return it->second.animation->Duration();
}

void Animator::EnterState(const std::string& stateName) {
    auto it = m_States.find(stateName);
    if (it == m_States.end()) {
        FIRE2D_WARN(("Animator: unknown state '" + stateName + "'").c_str());
        return;
    }
    // OnExit для прошлого state'а.
    if (!m_CurrentState.empty()) {
        auto prev = m_States.find(m_CurrentState);
        if (prev != m_States.end() && prev->second.onExit) prev->second.onExit();
    }
    m_CurrentState = stateName;
    m_StateTime    = 0.0f;
    if (m_Player) m_Player->Play(it->second.animation);
    if (it->second.onEnter) it->second.onEnter();
}

// EvalTransitions — проверяет all-state потом from-current; первый
// удовлетворённый transition выполняется. Возвращает true если перешли.
bool Animator::EvalTransitions() {
    const float dur = CurrentStateDuration();
    for (const auto& t : m_Transitions) {
        const bool matchesFrom = t.from.empty() || t.from == m_CurrentState;
        if (!matchesFrom) continue;

        // Exit-time gate: ждём пока state не отыграет минимум exitTime.
        if (t.hasExitTime) {
            if (dur > 0.0f && m_StateTime < t.exitTime * dur) continue;
        }

        // Condition: nullptr → "always" (типично с exitTime).
        if (t.condition && !t.condition(*this)) continue;

        EnterState(t.to);
        // Consume все triggers — fire'нувший transition их съедает,
        // даже если condition напрямую их не читал (Unity-style).
        m_Triggers.clear();
        return true;
    }
    return false;
}

// --- Component lifecycle ---

void Animator::OnStart() {
    if (gameObject) {
        m_Player = gameObject->GetComponent<SpriteAnimator>();
        if (!m_Player) {
            FIRE2D_WARN("Animator requires sibling SpriteAnimator on same GameObject — "
                         "no animation will play.");
        }
    }
    if (!m_DefaultState.empty()) EnterState(m_DefaultState);
}

void Animator::OnUpdate(float dt) {
    m_StateTime += dt;
    EvalTransitions();
}

} // namespace Fire2D
