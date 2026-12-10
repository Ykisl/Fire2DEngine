#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Selectable.h"

#include <functional>

namespace Fire2D::UI {

// Кнопка - Selectable + callback на click. Аналог Unity Button.
//
// Использование:
//   auto* btnGo = Instantiate<GameObject>();
//   btnGo->SetParent(canvas);
//   btnGo->AddComponent<RectTransform>()->sizeDelta = { 200, 60 };
//   auto* img = btnGo->AddComponent<Image>(); img->color = ...;
//   auto* btn = btnGo->AddComponent<Button>();
//   btn->targetGraphic = img;
//   btn->onClick = [] { ... };
class FIRE2D_EXPORT Button : public Selectable {
public:
    ~Button() override;

    std::function<void()> onClick;
    std::function<void()> onRightClick;

    void OnPointerClick() override {
        if (interactable && onClick) onClick();
    }
    void OnPointerRightClick() {
        if (interactable && onRightClick) onRightClick();
    }
    // Enter / Confirm на выбранной кнопке - то же, что клик.
    void OnSubmit() override {
        if (interactable && onClick) onClick();
    }
};

} // namespace Fire2D::UI
