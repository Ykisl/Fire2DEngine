#pragma once

#include <functional>
#include <string>

namespace Fire2D {

class Animator;

// AnimatorTransition - ребро state-graph'а. Срабатывает когда condition
// возвращает true.
//
// from = "" означает **any-state transition** - может сработать из любого
// текущего state'а (Unity AnyState - для глобальных событий: hit, die).
// from = "<state name>" - только из этого state'а.
//
// hasExitTime: если true, transition не fire'ит до тех пор пока текущая
// анимация не отыграет минимум exitTime (доля длительности 0..1). Полезно
// чтобы attack-анимация всегда доигрывалась до конца перед переходом в idle.
//
// condition: предикат, читающий параметры Animator'а. Возвращает true →
// transition fire'ит. nullptr означает "always" (типично с hasExitTime).
struct AnimatorTransition {
    std::string                                  from;            // "" = any state
    std::string                                  to;
    std::function<bool(const Animator&)>         condition;       // optional
    bool                                         hasExitTime = false;
    float                                        exitTime    = 1.0f;  // 0..1 от длительности
};

} // namespace Fire2D
