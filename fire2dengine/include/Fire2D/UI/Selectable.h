#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/UI/Navigation.h"
#include "Fire2D/UI/PointerHandler.h"

#include <vector>

namespace Fire2D::UI {

class Image;

// Базовый интерактивный UI-Component. State-machine из 4 состояний (как
// Unity Selectable), переходы автоматом из IPointerHandler-событий. Если
// `targetGraphic` задан - на каждой смене состояния его color меняется
// на соответствующий *Color поля (Unity ColorBlock-эквивалент).
//
// Наследники (Button, Toggle, ...) переопределяют OnStateChanged для
// custom-поведения и OnPointerClick / OnPointerDown для основной логики.
class FIRE2D_EXPORT Selectable : public Component, public IPointerHandler {
public:
    // Один интерактивный элемент на объект: Button, Toggle, Slider, Scrollbar -
    // и друг с другом (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = Selectable;

    // Unity-style: Pressed > Hover > Selected > Normal (Disabled overrides all).
    // Selected - эксклюзивный фокус, который EventSystem держит ровно на одном
    // Selectable в сцене (как Unity EventSystem.currentSelectedGameObject).
    enum class State { Normal, Selected, Hover, Pressed, Disabled };

    bool   interactable  = true;     // false → Disabled, события игнорятся
    Image* targetGraphic = nullptr;  // на чём показывать state-tint
    Color  normalColor   = { 1.00f, 1.00f, 1.00f, 1.0f };
    Color  hoverColor    = { 0.92f, 0.92f, 0.92f, 1.0f };
    Color  pressedColor  = { 0.78f, 0.78f, 0.78f, 1.0f };
    Color  selectedColor = { 0.92f, 0.92f, 0.92f, 1.0f }; // = hoverColor: выбор с геймпада виден
    Color  disabledColor = { 0.50f, 0.50f, 0.50f, 0.6f };

    // Навигация с геймпада / клавиатуры (EventSystem: стрелки, крестовина, стик).
    Navigation navigation;

    State CurrentState() const { return m_State; }
    bool  IsSelected()   const { return m_IsSelected; }

    Selectable();
    ~Selectable() override;

    // Можно ли выбрать навигацией: объект жив и активен, interactable, mode != None.
    bool IsNavigable() const;
    // Сосед в направлении (Unity FindSelectable): Explicit - заданный, иначе
    // ближайший по направлению Selectable того же Canvas. nullptr - нет.
    Selectable* FindSelectable(MoveDirection dir) const;
    Selectable* FindSelectableOnUp()    const { return FindSelectable(MoveDirection::Up); }
    Selectable* FindSelectableOnDown()  const { return FindSelectable(MoveDirection::Down); }
    Selectable* FindSelectableOnLeft()  const { return FindSelectable(MoveDirection::Left); }
    Selectable* FindSelectableOnRight() const { return FindSelectable(MoveDirection::Right); }
    // Все живые Selectable (в порядке создания).
    static const std::vector<Selectable*>& AllSelectables();

    // Навигационные события (диспатчит EventSystem выбранному).
    virtual bool OnMove(MoveDirection /*dir*/) { return false; }   // true - направление съедено (Slider)
    virtual void OnSubmit() {}                                      // Enter / Confirm
    virtual void OnCancel() {}                                      // Escape / Cancel

    // IPointerHandler - диспатчатся EventSystem'ом.
    void OnPointerEnter() override;
    void OnPointerExit()  override;
    void OnPointerDown()  override;
    void OnPointerUp()    override;

    // Hooks для наследников.
    virtual void OnStateChanged() {}
    virtual void OnSelect()       {}
    virtual void OnDeselect()     {}

    // Вызывается EventSystem'ом - НЕ дёргать вручную (используется при click
    // и при потере фокуса). Если хочется программно выделить - пройди через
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

} // namespace Fire2D::UI
