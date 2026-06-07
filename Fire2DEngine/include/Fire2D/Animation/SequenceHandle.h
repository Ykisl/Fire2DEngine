#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/SequenceImpl.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Animation/TweenLoopType.h"

#include <functional>
#include <memory>

namespace Fire2D::Animation {

// Публичный handle для Sequence — composite tween, состоящий из child
// tween'ов разложенных по timeline. Поддерживает sequential Append и
// parallel Insert(time).
//
// Создаётся через factory `Animation::Sequence()` (см. Tween.h).
class FIRE2D_EXPORT SequenceHandle {
public:
    SequenceHandle() = default;
    explicit SequenceHandle(std::shared_ptr<SequenceImpl> impl) : m_Impl(std::move(impl)) {}

    // --- Building (sequential) -----------------------------------------------
    // Child tween добавляется ПОСЛЕ предыдущего step'а. Handle детачится из
    // TweenManager — Sequence тикает его сам.
    SequenceHandle& Append        (TweenHandle child);
    // Пауза между step'ами. Накопительно сдвигает следующие Append'ы.
    SequenceHandle& AppendInterval(float seconds);
    // Inline-callback в точке после предыдущего Append.
    SequenceHandle& AppendCallback(std::function<void()> cb);

    // --- Building (parallel via Insert at specific time) ---------------------
    // Child запускается в abs time `atTime` от начала Sequence. Несколько
    // Insert'ов на одинаковое время → они идут параллельно.
    SequenceHandle& Insert        (float atTime, TweenHandle child);
    SequenceHandle& InsertCallback(float atTime, std::function<void()> cb);

    // --- Config (chainable) --------------------------------------------------
    SequenceHandle& SetDelay  (float seconds);
    SequenceHandle& SetLoops  (int loops, TweenLoopType type = TweenLoopType::Restart);
    SequenceHandle& OnComplete(std::function<void()> cb);
    SequenceHandle& OnKill    (std::function<void()> cb);

    // --- State control -------------------------------------------------------
    void Pause();
    void Resume();
    void Kill();

    bool IsActive()    const;
    bool IsValid()     const { return static_cast<bool>(m_Impl); }
    float Duration()   const { return m_Impl ? m_Impl->totalDuration : 0.0f; }
    int   StepCount()  const { return m_Impl ? (int)m_Impl->steps.size() : 0; }

private:
    std::shared_ptr<SequenceImpl> m_Impl;
};

} // namespace Fire2D::Animation
