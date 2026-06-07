#include "Fire2D/Animation/SequenceHandle.h"

#include "Fire2D/Animation/TweenManager.h"

#include <algorithm>

namespace Fire2D::Animation {

namespace {

// Помогает: где заканчивается timeline уже добавленных step'ов (для Append).
float TimelineEnd(const SequenceImpl& s) {
    float maxEnd = 0.0f;
    for (const auto& step : s.steps) {
        const float end = step.startTime + step.duration;
        if (end > maxEnd) maxEnd = end;
    }
    return maxEnd;
}

void UpdateDuration(SequenceImpl& s) {
    s.totalDuration = TimelineEnd(s);
}

} // namespace

SequenceHandle& SequenceHandle::Append(TweenHandle child) {
    if (!m_Impl) return *this;
    auto childImpl = child.Detach();
    if (!childImpl) return *this;

    SequenceStep step;
    step.startTime = TimelineEnd(*m_Impl);
    step.duration  = childImpl->duration;
    step.child     = std::move(childImpl);
    m_Impl->steps.push_back(std::move(step));
    UpdateDuration(*m_Impl);
    return *this;
}

SequenceHandle& SequenceHandle::AppendInterval(float seconds) {
    if (!m_Impl) return *this;
    SequenceStep step;
    step.startTime = TimelineEnd(*m_Impl);
    step.duration  = seconds < 0.0f ? 0.0f : seconds;
    m_Impl->steps.push_back(std::move(step));
    UpdateDuration(*m_Impl);
    return *this;
}

SequenceHandle& SequenceHandle::AppendCallback(std::function<void()> cb) {
    if (!m_Impl) return *this;
    SequenceStep step;
    step.startTime = TimelineEnd(*m_Impl);
    step.duration  = 0.0f;
    step.callback  = std::move(cb);
    m_Impl->steps.push_back(std::move(step));
    // duration не меняем — callback мгновенный.
    UpdateDuration(*m_Impl);
    return *this;
}

SequenceHandle& SequenceHandle::Insert(float atTime, TweenHandle child) {
    if (!m_Impl) return *this;
    auto childImpl = child.Detach();
    if (!childImpl) return *this;

    SequenceStep step;
    step.startTime = atTime < 0.0f ? 0.0f : atTime;
    step.duration  = childImpl->duration;
    step.child     = std::move(childImpl);
    m_Impl->steps.push_back(std::move(step));
    UpdateDuration(*m_Impl);
    return *this;
}

SequenceHandle& SequenceHandle::InsertCallback(float atTime, std::function<void()> cb) {
    if (!m_Impl) return *this;
    SequenceStep step;
    step.startTime = atTime < 0.0f ? 0.0f : atTime;
    step.duration  = 0.0f;
    step.callback  = std::move(cb);
    m_Impl->steps.push_back(std::move(step));
    UpdateDuration(*m_Impl);
    return *this;
}

SequenceHandle& SequenceHandle::SetDelay(float seconds) {
    if (m_Impl) m_Impl->delay = seconds < 0.0f ? 0.0f : seconds;
    return *this;
}
SequenceHandle& SequenceHandle::SetLoops(int loops, TweenLoopType type) {
    if (m_Impl) {
        m_Impl->loops          = loops;
        m_Impl->loopsRemaining = loops;
        m_Impl->loopType       = type;
    }
    return *this;
}
SequenceHandle& SequenceHandle::OnComplete(std::function<void()> cb) {
    if (m_Impl) m_Impl->onComplete = std::move(cb);
    return *this;
}
SequenceHandle& SequenceHandle::OnKill(std::function<void()> cb) {
    if (m_Impl) m_Impl->onKill = std::move(cb);
    return *this;
}

void SequenceHandle::Pause() {
    if (m_Impl && m_Impl->state == TweenState::Playing) m_Impl->state = TweenState::Paused;
}
void SequenceHandle::Resume() {
    if (m_Impl && m_Impl->state == TweenState::Paused) m_Impl->state = TweenState::Playing;
}
void SequenceHandle::Kill() {
    if (m_Impl && m_Impl->state != TweenState::Killed &&
                  m_Impl->state != TweenState::Completed) {
        m_Impl->state = TweenState::Killed;
    }
}
bool SequenceHandle::IsActive() const {
    return m_Impl && (m_Impl->state == TweenState::Playing ||
                      m_Impl->state == TweenState::Paused);
}

} // namespace Fire2D::Animation
