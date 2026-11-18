#pragma once

// Gamepad - один слот ввода (Input::GetGamepad(slot), Input::PrimaryGamepad()).
// Объект слота живёт всю программу: указатель можно хранить, после отключения
// он просто IsConnected() == false и отдаёт нейтральные значения; тот же
// геймпад при переподключении возвращается в свой слот.
//
//   Gamepad* pad = Input::PrimaryGamepad();          // последний активный, не nullptr
//   if (pad->IsPressed(pad->ConfirmButton())) Confirm();   // A / Cross / A(Nintendo, справа)
//   Vec2 move = pad->LeftStick();                     // deadzone уже применён
//   pad->SetRumble(0.6f, 0.3f, 0.2f);                 // low/high мотор, 0.2 с
//   pad->SetLightColor(Color::Red());                 // DualSense/DualShock 4; иначе no-op
//   if (auto* ds = pad->DualSense()) ds->SetRightTriggerEffect(TriggerEffect::Feedback(3, 6));
//
// Кнопки - по позиции (GamepadButton::South = нижняя кнопка ромба на любом
// геймпаде), подписи для подсказок - Label / ButtonName.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Input/DualSense.h"
#include "Fire2D/Input/GamepadDevice.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

#include <memory>
#include <string>
#include <vector>

namespace Fire2D::Input {

class GamepadManager;

class FIRE2D_EXPORT Gamepad {
public:
    Gamepad(const Gamepad&) = delete;
    Gamepad& operator=(const Gamepad&) = delete;

    // --- Устройство ----------------------------------------------------------
    int                Slot() const { return m_Slot; }
    bool               IsConnected() const { return m_Device != nullptr; }
    bool               WasConnectedThisFrame() const    { return m_ConnectedThisFrame; }
    bool               WasDisconnectedThisFrame() const { return m_DisconnectedThisFrame; }
    const GamepadInfo& Info() const { return m_Info; }
    GamepadFamily      Family() const { return m_Info.family; }
    GamepadModel       Model() const { return m_Info.model; }
    const std::string& Name() const { return m_Info.name; }
    bool               Has(GamepadFeature f) const { return IsConnected() && m_Info.Has(f); }

    // --- Кнопки (защёлки: короткое нажатие между кадрами не теряется) ----------
    bool IsDown    (GamepadButton b) const;
    bool IsPressed (GamepadButton b) const;   // нажата в этом кадре
    bool IsReleased(GamepadButton b) const;   // отпущена в этом кадре
    // Первая нажатая в этом кадре кнопка ("Press any button", ребинд); Count - нет.
    GamepadButton AnyPressed() const;

    // --- Стики и триггеры (с deadzone) -----------------------------------------
    Math::Vec2 LeftStick() const;             // [-1,1], Y вверх, радиальная deadzone
    Math::Vec2 RightStick() const;
    float      LeftTrigger() const;           // [0,1]
    float      RightTrigger() const;
    float      Axis(GamepadAxis a) const;
    Math::Vec2 DPad() const;                  // крестовина как вектор: (-1..1, -1..1)
    // Без обработки - как отдаёт устройство.
    float      RawAxis(GamepadAxis a) const;
    Math::Vec2 RawLeftStick() const;
    Math::Vec2 RawRightStick() const;

    // Настройки слота (сохраняются при переподключении).
    float stickDeadzoneMin   = 0.125f;  // меньше - ноль
    float stickDeadzoneMax   = 0.925f;  // больше - единица (железо редко даёт ровно 1)
    float triggerPressPoint  = 0.5f;    // порог кнопок LeftTrigger / RightTrigger

    // --- Движение и тачпад (Has(Gyro / Accelerometer / Touchpad)) ---------------
    Math::Vec3          Gyro() const;           // рад/с: X вправо, Y вверх, Z к игроку
    Math::Vec3          GyroDelta() const;      // рад за этот кадр (прицеливание без дрожи от fps)
    Math::Vec3          Accelerometer() const;  // g
    const GamepadTouch& Touch(int index) const; // index < kMaxGamepadTouches
    GamepadBattery      Battery() const;

    // --- Вывод (без поддержки - no-op) ------------------------------------------
    // low - тяжёлый мотор, high - лёгкий; duration > 0 - выключится сам через
    // столько секунд, 0 - до следующего вызова.
    void SetRumble(float low, float high, float duration = 0.0f);
    void StopRumble() { SetRumble(0.0f, 0.0f); }
    void SetLightColor(Color c);                // цвет в пространстве автора (sRGB)
    void SetPlayerLeds(uint8_t mask);           // сырые биты индикатора
    void SetPlayerIndex(int index);             // стандартный рисунок для игрока index (0..); -1 - погасить
    float RumbleLow()  const { return m_Output.rumbleLow; }
    float RumbleHigh() const { return m_Output.rumbleHigh; }

    // --- Подписи -----------------------------------------------------------------
    ButtonLabel   Label(GamepadButton b) const;       // для кнопок ромба
    const char*   ButtonName(GamepadButton b) const;  // "Cross", "LB", "ZL", "Options", "+"...
    GamepadButton ConfirmButton() const;              // East у Nintendo, иначе South
    GamepadButton CancelButton() const;

    // --- Возможности модели --------------------------------------------------------
    DualSenseControls* DualSense();                    // nullptr - не DualSense (или без HID)

    // --- Отладка ---------------------------------------------------------------------
    bool               LastRawReport(std::vector<uint8_t>& out) const;
    GamepadDeviceStats Stats() const;

private:
    friend class GamepadManager;
    friend class DualSenseControls;

    explicit Gamepad(int slot) : m_Slot(slot), m_DualSense(*this) {}

    void Attach(std::shared_ptr<IGamepadDevice> device);
    void Detach();
    void Update(float dt);                    // кадр: снимок устройства + защёлки
    void ClearFrameFlags();
    void PushOutput();
    // Вывод "как при подключении": без вибрации, триггеры свободны, Mute
    // погашен, индикатор и лайтбар - по номеру слота. Подключение и выход из игры.
    void ResetOutputToDefaults();
    bool HadActivity() const { return m_Activity; }

    int                             m_Slot;
    std::shared_ptr<IGamepadDevice> m_Device;
    GamepadInfo                     m_Info;
    std::string                     m_LastIdentity;   // последнее устройство слота

    GamepadState m_State;
    uint32_t     m_Down = 0, m_Prev = 0, m_Pressed = 0, m_Released = 0;
    Math::Vec3   m_GyroDelta{};
    bool         m_Activity = false;
    bool         m_ConnectedThisFrame = false, m_DisconnectedThisFrame = false;

    GamepadOutput m_Output;
    float         m_RumbleTimer = 0.0f;       // > 0 - остаток длительности вибрации

    DualSenseControls m_DualSense;
};

} // namespace Fire2D::Input
