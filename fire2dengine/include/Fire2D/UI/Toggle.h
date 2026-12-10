#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Graphic.h"
#include "Fire2D/UI/Selectable.h"

#include <functional>

namespace Fire2D::UI {

// Unity-style Toggle (checkbox / radio). Selectable + bool state + опц.
// `checkmark` Graphic, который показывается/прячется по isOn.
//
// Использование:
//   auto* go = Instantiate<GameObject>();
//   go->SetParent(canvas);
//   go->AddComponent<RectTransform>()->sizeDelta = { 32, 32 };
//   auto* bg = go->AddComponent<Image>(); // фон чекбокса
//   auto* tog = go->AddComponent<Toggle>();
//   tog->targetGraphic = bg;
//   tog->onValueChanged = [](bool on) { ... };
//   // checkmark - отдельный Image (child или sibling)
//   tog->checkmark = checkmarkImage;
//   tog->SetIsOn(true);  // или просто tog->isOn = true перед первым кадром
class FIRE2D_EXPORT Toggle : public Selectable {
public:
    ~Toggle() override;

    bool   isOn       = false;
    Graphic* checkmark = nullptr; // показ/скрытие по isOn

    std::function<void(bool)> onValueChanged;

    void OnPointerClick() override {
        if (!interactable) return;
        SetIsOn(!isOn);
    }
    void OnSubmit() override {
        if (!interactable) return;
        SetIsOn(!isOn);
    }

    void SetIsOn(bool value) {
        if (value == isOn) return;
        isOn = value;
        ApplyCheckmark();
        if (onValueChanged) onValueChanged(isOn);
    }

    void OnAttach() override { ApplyCheckmark(); }
    void OnUpdate(float /*dt*/) override { ApplyCheckmark(); }

private:
    void ApplyCheckmark() {
        if (checkmark) checkmark->SetEnabled(isOn);
    }
};

} // namespace Fire2D::UI
