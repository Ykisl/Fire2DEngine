#include "Fire2D/Animation/TweenHandle.h"

#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D::Animation {

TweenHandle& TweenHandle::SetEase(Easing e) {
    if (m_Impl) m_Impl->easing = e;
    return *this;
}
TweenHandle& TweenHandle::SetDelay(float seconds) {
    if (m_Impl) m_Impl->delay = seconds < 0.0f ? 0.0f : seconds;
    return *this;
}
TweenHandle& TweenHandle::SetLoops(int loops, TweenLoopType type) {
    if (m_Impl) {
        m_Impl->loops          = loops;
        m_Impl->loopsRemaining = loops;
        m_Impl->loopType       = type;
    }
    return *this;
}
TweenHandle& TweenHandle::SetOwner(GameObject* go) {
    if (m_Impl) m_Impl->owner = go ? go->Lifetime() : nullptr;
    return *this;
}
TweenHandle& TweenHandle::OnComplete(std::function<void()> cb) {
    if (m_Impl) m_Impl->onComplete = std::move(cb);
    return *this;
}
TweenHandle& TweenHandle::OnUpdate(std::function<void(float t)> cb) {
    if (m_Impl) m_Impl->onUpdate = std::move(cb);
    return *this;
}
TweenHandle& TweenHandle::OnKill(std::function<void()> cb) {
    if (m_Impl) m_Impl->onKill = std::move(cb);
    return *this;
}

void TweenHandle::Pause() {
    if (m_Impl && m_Impl->state == TweenState::Playing) m_Impl->state = TweenState::Paused;
}
void TweenHandle::Resume() {
    if (m_Impl && m_Impl->state == TweenState::Paused) m_Impl->state = TweenState::Playing;
}
void TweenHandle::Kill() {
    if (m_Impl && m_Impl->state != TweenState::Killed &&
                  m_Impl->state != TweenState::Completed) {
        m_Impl->state = TweenState::Killed;
    }
}

bool TweenHandle::IsActive() const {
    return m_Impl && (m_Impl->state == TweenState::Playing ||
                      m_Impl->state == TweenState::Paused);
}

std::shared_ptr<TweenImpl> TweenHandle::Detach() {
    if (!m_Impl) return nullptr;
    TweenManager::Instance().Detach(m_Impl);
    auto impl = m_Impl;
    m_Impl.reset();
    return impl;
}

} // namespace Fire2D::Animation
