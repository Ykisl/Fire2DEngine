#pragma once

// Действие игры ("Jump", "Move", "Fire") с привязками к любым устройствам.
// Игра спрашивает действие, а не клавишу - одинаково для клавиатуры, мыши и
// любого геймпада:
//
//   auto& jump = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
//   auto& move = map.AddVector2("Move")
//                   .BindVector(Key::W, Key::S, Key::A, Key::D)
//                   .Bind(GamepadControl::LeftStick).Bind(GamepadControl::DPad);
//   if (jump.IsPressed()) ...;   velocity = move.Vector() * speed;
//
// Несколько привязок объединяются: кнопка нажата, если нажата любая; ось и
// вектор берутся у привязки с наибольшей величиной. Состояние обновляется раз
// в кадр (до OnUpdate), короткое нажатие между кадрами не теряется.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/InputBinding.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace Fire2D::Input {

class Gamepad;
class InputActionMap;

enum class ActionType : uint8_t {
    Button,     // IsDown / IsPressed / IsReleased; Value - сила нажатия [0, 1]
    Axis,       // Value [-1, 1]
    Vector2,    // Vector (длина <= 1 у составных привязок)
};

class FIRE2D_EXPORT InputAction {
public:
    InputAction(const InputAction&) = delete;
    InputAction& operator=(const InputAction&) = delete;

    const std::string& Name() const { return m_Name; }
    ActionType         Type() const { return m_Type; }
    InputActionMap&    Map()  const { return m_Map; }

    // --- Привязки (цепочкой) ----------------------------------------------------
    InputAction& Bind(InputControl control, float scale = 1.0f);
    InputAction& BindAxis(InputControl negative, InputControl positive);
    InputAction& BindVector(InputControl up, InputControl down, InputControl left, InputControl right);

    float pressPoint = 0.5f;   // аналоговое значение, с которого действие "нажато"

    // --- Состояние кадра ----------------------------------------------------------
    bool       IsDown()     const { return m_Down; }
    bool       IsPressed()  const { return m_Pressed; }
    bool       IsReleased() const { return m_Released; }
    float      Value()      const { return m_Value; }
    Math::Vec2 Vector()     const { return m_Vector; }
    float      HeldTime()   const { return m_HeldTime; }   // секунд удерживается; 0 - отпущено

    // Устройство, которое управляло действием последним.
    InputScheme LastScheme()  const { return m_LastScheme; }
    Gamepad*    LastGamepad() const { return m_LastGamepad; }

    // --- Привязки для подсказок и переназначения -----------------------------------
    std::vector<InputBinding>&       Bindings()       { return m_Bindings; }
    const std::vector<InputBinding>& Bindings() const { return m_Bindings; }
    int                 BindingIndex(InputScheme scheme) const;   // первая привязка схемы; -1 - нет
    const InputBinding* BindingFor(InputScheme scheme) const;
    // Подсказка: "Space", "Cross", "W/A/S/D". Без аргументов - по текущей схеме набора.
    std::string DisplayName() const;
    std::string DisplayName(InputScheme scheme, const Gamepad* pad) const;

private:
    friend class InputActionMap;

    InputAction(InputActionMap& map, std::string name, ActionType type);
    InputAction& Add(BindingKind kind, std::initializer_list<InputControl> parts, float scale);
    // Возвращает true, если действием в этом кадре управляли (для схемы набора).
    bool Update(float dt, bool keyboardMouse, int gamepadSlot, bool suppressEdges);
    void Reset();

    InputActionMap&           m_Map;
    std::string               m_Name;
    ActionType                m_Type;
    std::vector<InputBinding> m_Bindings;

    bool        m_Down = false, m_Pressed = false, m_Released = false;
    float       m_Value = 0.0f;
    Math::Vec2  m_Vector{};
    float       m_HeldTime = 0.0f;
    InputScheme m_LastScheme = InputScheme::None;
    Gamepad*    m_LastGamepad = nullptr;
};

} // namespace Fire2D::Input
