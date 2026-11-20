#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Component.h"

#include <cstdint>

namespace Fire2D::UI {

// Unity-style ContentSizeFitter. Ставится Component'ом на тот же GameObject,
// что и какой-то ILayoutElement (LayoutGroup, либо в будущем Text/Image).
// Сам себя подсасывает к lifecycle через Component::OnLateUpdate -
// LayoutGroup о нём ничего не знает, обратной ссылки нет.
//
// При активном fit'е sizeDelta RectTransform'а подгоняется под
// `ILayoutElement::PreferredSize()` каждый кадр (с собственным dirty-чеком,
// чтобы не дёргать sizeDelta зря).
//
// Подразумевается pinpoint-anchor RectTransform (anchorMin == anchorMax),
// иначе sizeDelta - это offset от anchor span, и установка через fitter
// даёт неожиданный итоговый размер.
//
// Порядок Scene::Update гарантирует: все Component'ы (включая ContentSizeFitter)
// получают OnLateUpdate ДО GameObject'а. Поэтому LayoutGroup-GameObject в
// своём OnLateUpdate уже видит обновлённый sizeDelta и корректно раскладывает
// детей.
class FIRE2D_EXPORT ContentSizeFitter : public Component {
public:
    // Один на объект: два писали бы один sizeDelta (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = ContentSizeFitter;

    enum class Fit : uint8_t {
        Unconstrained,   // не трогать ось
        PreferredSize,   // sizeDelta = PreferredSize по этой оси
    };

    Fit fitWidth  = Fit::Unconstrained;
    Fit fitHeight = Fit::Unconstrained;

    // Шорткат - задать одно значение для обеих осей.
    void SetFit(Fit f) { fitWidth = f; fitHeight = f; }

    // Принудительно пересчитать на следующем OnLateUpdate, даже если
    // PreferredSize не изменилась (полезно при ручной смене fit-режима).
    void MarkDirty() { m_HasLast = false; }

    void OnLateUpdate(float dt) override;

private:
    Math::Vec2 m_LastPref = { 0.0f, 0.0f };
    bool       m_HasLast  = false;
};

} // namespace Fire2D::UI
