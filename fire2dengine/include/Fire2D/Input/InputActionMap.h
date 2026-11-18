#pragma once

// Набор действий ("Gameplay", "Menu"): включается и выключается целиком,
// слушает заданные устройства, помнит текущую схему управления (клавиатура
// или геймпад - по последнему вводу) и сохраняет переназначения.
//
//   InputActionMap gameplay("Gameplay");                // обновляется движком сам
//   auto& jump = gameplay.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
//
//   // Локальный мультиплеер: у каждого игрока свой набор.
//   p1.useKeyboardMouse = true;  p1.gamepadSlot = 0;
//   p2.useKeyboardMouse = false; p2.gamepadSlot = 1;
//
//   // Переназначения - текст для файла настроек.
//   std::ofstream(path) << gameplay.SaveOverrides();
//   gameplay.LoadOverrides(text);
//
// Набор должен жить, пока используется (член сцены / объекта / статик):
// движок обновляет все живые наборы раз в кадр, до OnUpdate.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/InputAction.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Input {

inline constexpr int kAnyGamepad = -1;   // любой подключённый геймпад
inline constexpr int kNoGamepad  = -2;   // геймпады не слушать

class FIRE2D_EXPORT InputActionMap {
public:
    explicit InputActionMap(std::string name = {});
    ~InputActionMap();
    InputActionMap(const InputActionMap&) = delete;
    InputActionMap& operator=(const InputActionMap&) = delete;

    const std::string& Name() const { return m_Name; }

    InputAction& AddButton (std::string name);
    InputAction& AddAxis   (std::string name);
    InputAction& AddVector2(std::string name);
    InputAction* Find(std::string_view name) const;
    const std::vector<std::unique_ptr<InputAction>>& Actions() const { return m_Actions; }

    // Выключенный набор отдаёт нейтральные значения. Включение не порождает
    // IsPressed от уже зажатых кнопок.
    void Enable();
    void Disable();
    bool IsEnabled() const { return m_Enabled; }

    // Устройства набора.
    bool useKeyboardMouse = true;
    int  gamepadSlot      = kAnyGamepad;   // слот 0..7, kAnyGamepad или kNoGamepad

    // Текущая схема - по последнему вводу в действия набора.
    InputScheme CurrentScheme() const;
    Gamepad*    CurrentGamepad() const;    // для подписей; nullptr - нет подключённого

    // Переназначения: строки "Action/binding[/part]=Control" (part - negative /
    // positive / up / down / left / right). Сохраняются только отличия от кода.
    std::string SaveOverrides() const;
    int         LoadOverrides(std::string_view text);   // число применённых строк
    void        ResetOverrides();

    // Кадр набора (движок зовёт сам для всех живых наборов).
    void Update(float dt);

private:
    InputAction& Add(std::string name, ActionType type);

    std::string m_Name;
    std::vector<std::unique_ptr<InputAction>> m_Actions;
    bool        m_Enabled       = true;
    bool        m_SuppressEdges = false;
    InputScheme m_Scheme        = InputScheme::None;
    Gamepad*    m_Gamepad       = nullptr;
};

} // namespace Fire2D::Input
