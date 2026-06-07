#pragma once

namespace Fire2D::Animation {

// Lazy-захваченное начальное значение для tween apply'а.
//
// Зачем: Tween factories строят apply lambda сразу при создании TweenImpl,
// но в составе Sequence все children создаются ДО запуска sequence'а. Если
// захватить `start` eager'но в factory, second-stage children получат
// snapshot ДО первого stage'а — и анимация второго stage'а получит
// start == target == исходное значение, instant-snap без анимации.
//
// Решение: оборачиваем start в shared_ptr<LazyStart<T>>, lambda при первом
// вызове apply'a снимает текущее значение target'а в lazy->value. Дальше
// каждый apply lerp'ит lazy->value → target.
//
// Для Sequence.ResetSteps (на loop restart): сбросить captured=false для
// каждого child'а через TweenImpl::resetLazy callback.
template <typename T>
struct LazyStart {
    T    value{};
    bool captured = false;
};

} // namespace Fire2D::Animation
