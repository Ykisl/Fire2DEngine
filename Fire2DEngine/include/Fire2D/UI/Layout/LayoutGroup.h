#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Layout/ILayoutElement.h"
#include "Fire2D/UI/Layout/LayoutPadding.h"

#include <cstdint>

namespace Fire2D::UI {

// Базовая Layout-группа. Сама - `GameObject` (как Canvas/EventSystem), чтобы
// получить OnLateUpdate без вмешательства в Component-интерфейс.
//
// Использование:
//   auto* row = Instantiate<HorizontalLayoutGroup>();
//   row->SetParent(canvas);
//   row->AddComponent<RectTransform>()->sizeDelta = { 600, 80 };
//   row->spacing = 10;
//   for (...) {
//       auto* item = Instantiate<GameObject>();
//       item->SetParent(row);
//       item->AddComponent<RectTransform>()->sizeDelta = { 100, 60 };
//       item->AddComponent<Image>();
//   }
//
// Дети должны иметь RectTransform. Layout каждый кадр в OnLateUpdate
// проставляет им anchorMin/Max/pivot/anchoredPosition (для Grid также
// sizeDelta = cellSize).
class FIRE2D_EXPORT LayoutGroup : public GameObject, public ILayoutElement {
public:
    LayoutPadding padding = {};
    float         spacing = 0.0f;

    // ILayoutElement - preferred natural size. Каждая derived-группа
    // (Horizontal/Vertical/Grid) считает по своей логике учитывая
    // padding/spacing и sizeDelta детей. ContentSizeFitter читает только
    // через этот интерфейс, не знает про LayoutGroup.
    Math::Vec2 PreferredSize() const override = 0;

    // Финальный OnLateUpdate базы:
    //   1) Считает быстрый хеш входов (padding/spacing/childCount + дети
    //      sizeDelta + parent rect). Если хеш не изменился - skip layout.
    //   2) Иначе: ContentSizeFitter применяется к RectTransform'у, потом
    //      Layout() раздаёт positions.
    //
    // Принудительное обновление через MarkDirty() - например после ручного
    // изменения свойств layout'а в обход поллинга (доп. opt-in).
    void OnLateUpdate(float /*dt*/) override;
    void MarkDirty() { m_LastHash = 0; m_HasHash = false; }

protected:
    virtual void Layout() = 0;

private:
    // Возвращает быстрый хеш текущего layout-состояния. Если совпал с прошлым
    // кадром - Layout() и PreferredSize() пропускаются.
    uint64_t ComputeInputHash() const;

    uint64_t m_LastHash = 0;
    bool     m_HasHash  = false;
};

} // namespace Fire2D::UI
