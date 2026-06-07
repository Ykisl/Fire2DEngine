#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/UI/PointerHandler.h"

namespace Fire2D {

class Image;

// Базовый интерактивный UI-Component. State-machine из 4 состояний (как
// Unity Selectable), переходы автоматом из IPointerHandler-событий. Если
// `targetGraphic` задан — на каждой смене состояния его color меняется
// на соответствующий *Color поля (Unity ColorBlock-эквивалент).
//
// Наследники (Button, Toggle, ...) переопределяют OnStateChanged для
// custom-поведения и OnPointerClick / OnPointerDown для основной логики.
class FIRE2D_EXPORT Selectable : public Component, public IPointerHandler {
public:
    // Unity-style: Pressed > Hover > Selected > Normal (Disabled overrides all).
    // Selected — эксклюзивный фокус, который EventSystem держит ровно на одном
    // Selectable в сцене (как Unity EventSystem.currentSelectedGameObject).
    enum class State { Normal, Selected, Hover, Pressed, Disabled };

    bool       interactable  = true;    // false → Disabled, события игнорятся
    Image*     targetGraphic = nullptr; // на чём показывать state-tint
    Math::Vec4 normalColor    = { 1.0f, 1.0f, 1.0f, 1.0f };
    Math::Vec4 hoverColor     = { 0.92f, 0.92f, 0.92f, 1.0f };
    Math::Vec4 pressedColor   = { 0.78f, 0.78f, 0.78f, 1.0f };
    Math::Vec4 selectedColor  = { 1.0f, 1.0f, 1.0f, 1.0f }; // = normalColor by default
    Math::Vec4 disabledColor  = { 0.50f, 0.50f, 0.50f, 0.6f };

    State CurrentState() const { return m_State; }
    bool  IsSelected()   const { return m_IsSelected; }

    // IPointerHandler — диспатчатся EventSystem'ом.
    void OnPointerEnter() override;
    void OnPointerExit()  override;
    void OnPointerDown()  override;
    void OnPointerUp()    override;

    // Hooks для наследников.
    virtual void OnStateChanged() {}
    virtual void OnSelect()       {}
    virtual void OnDeselect()     {}

    // Вызывается EventSystem'ом — НЕ дёргать вручную (используется при click
    // и при потере фокуса). Если хочется программно выделить — пройди через
    // EventSystem::SetSelected(go).
    void NotifySelectionChanged(bool selected);

protected:
    void SetState(State s);
    void ApplyStateTint();

private:
    State m_State      = State::Normal;
    bool  m_IsHover    = false;
    bool  m_IsPressed  = false;
    bool  m_IsSelected = false;
};

} // namespace Fire2D
