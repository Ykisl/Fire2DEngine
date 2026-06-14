#pragma once

#include "Fire2D/Animation/TweenImpl.h"
#include "Fire2D/Animation/TweenLoopType.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Fire2D::Animation {

// Один step в Sequence. Либо тween-child (с child impl), либо инлайновый
// callback в timeline (child = null). Interval - это step с child=null +
// callback=null, просто продлевает totalDuration.
struct SequenceStep {
    float                       startTime = 0.0f;  // абсолютный t в Sequence
    float                       duration  = 0.0f;
    std::shared_ptr<TweenImpl>  child;              // null = callback или interval
    std::function<void()>       callback;
    bool                        fired     = false;  // для callback'ов: уже выстрелил
    bool                        childDone = false;  // для child: уже apply'нул финал
};

// Внутреннее состояние Sequence. SequenceHandle / TweenManager работают
// через shared_ptr<SequenceImpl>.
struct SequenceImpl {
    std::vector<SequenceStep>  steps;
    float                       totalDuration = 0.0f;

    // Time / loops
    float                       elapsed       = 0.0f;
    float                       delay         = 0.0f;
    float                       delayElapsed  = 0.0f;
    int                         loops         = 0;   // -1 = infinite
    int                         loopsRemaining = 0;
    TweenLoopType               loopType      = TweenLoopType::Restart;

    // State
    TweenState                  state         = TweenState::Playing;

    // Callbacks
    std::function<void()>       onComplete;
    std::function<void()>       onKill;
};

} // namespace Fire2D::Animation
