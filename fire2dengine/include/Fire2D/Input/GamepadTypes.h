#pragma once

// Типы геймпадов: кнопки по ПОЗИЦИИ (South/East/West/North - нижняя/правая/
// левая/верхняя кнопка ромба, как в SDL3 / Unity buttonSouth), оси, семейство и
// модель устройства, возможности, батарея, тач.
//
// Позиционная схема одинакова для всех геймпадов: South - это Cross на
// PlayStation, A на Xbox и B на Nintendo. Подписи на корпусе - через
// Gamepad::Label / ButtonName, кнопка "подтвердить" - Gamepad::ConfirmButton.

#include "Fire2D/Math/Vec2.h"

#include <cstdint>
#include <string>

namespace Fire2D::Input {

enum class GamepadButton : uint8_t {
    South, East, West, North,           // ромб: Cross/Circle/Square/Triangle, A/B/X/Y (Xbox), B/A/Y/X (Nintendo)
    LeftShoulder, RightShoulder,        // L1/R1, LB/RB, L/R
    LeftTrigger, RightTrigger,          // L2/R2, LT/RT, ZL/ZR - нажат, когда ось >= triggerPressPoint
    LeftStick, RightStick,              // клик стиком: L3/R3, LS/RS
    Back, Start, Guide,                 // Create|Share / Options;  View / Menu;  - / +;  PS / Xbox / Home
    DPadUp, DPadDown, DPadLeft, DPadRight,
    Touchpad,                           // клик тачпада (DualShock 4, DualSense)
    Misc1,                              // Mute (DualSense), Share (Xbox Series), Capture (Switch)
    LeftPaddle1, RightPaddle1,          // задние лепестки (DualSense Edge, Xbox Elite)
    LeftPaddle2, RightPaddle2,
    LeftFn, RightFn,                    // Fn-кнопки DualSense Edge

    Count,
};
static_assert((int)GamepadButton::Count <= 32, "кнопки геймпада хранятся битовой маской uint32");

inline constexpr uint32_t ButtonBit(GamepadButton b) { return 1u << (uint32_t)b; }

enum class GamepadAxis : uint8_t {
    LeftX, LeftY,          // [-1, 1], Y вверх
    RightX, RightY,
    LeftTrigger, RightTrigger,   // [0, 1]

    Count,
};

// Семейство - раскладка и подписи кнопок. Сторонние пады в режиме XInput -
// Xbox, неизвестные HID/DirectInput-пады - Unknown (подписи как у Xbox).
enum class GamepadFamily : uint8_t {
    Unknown,
    Xbox,           // Microsoft и XInput-совместимые
    PlayStation,    // Sony
    Nintendo,
};

enum class GamepadModel : uint8_t {
    Unknown,
    // Xbox
    Xbox360,
    XboxOne,            // One / One S
    XboxElite,          // Elite / Elite Series 2
    XboxSeries,         // Series X|S
    // PlayStation
    DualShock3,
    DualShock4,
    DualSense,
    DualSenseEdge,
    // Nintendo
    SwitchPro,
    JoyConLeft,
    JoyConRight,
    JoyConPair,         // два Joy-Con как один геймпад (charging grip)
};

enum class GamepadConnection : uint8_t {
    Unknown,
    Usb,
    Bluetooth,
    Wireless,           // фирменный донгл (Xbox Wireless Adapter, DS4 USB-адаптер)
    Virtual,            // Input::ConnectVirtualGamepad (тесты, повторы, сеть)
};

// Откуда пришло устройство: свой HID-драйвер (всё железо - LED, гироскоп,
// адаптивные триггеры), XInput (Windows, Xbox-совместимые), Generic (GLFW -
// маппинг из базы SDL, только кнопки и оси).
enum class GamepadBackend : uint8_t {
    Generic,
    XInput,
    Hid,
    Virtual,
};

// Возможности конкретного устройства (битовая маска в GamepadInfo::features).
// Вызов без поддержки - тихий no-op: игре не нужны ветки по модели.
enum class GamepadFeature : uint32_t {
    None             = 0,
    Rumble           = 1u << 0,   // два мотора: low (тяжёлый) / high (лёгкий)
    Light            = 1u << 1,   // RGB-подсветка (лайтбар)
    PlayerLeds       = 1u << 2,   // индикатор номера игрока
    Gyro             = 1u << 3,
    Accelerometer    = 1u << 4,
    Touchpad         = 1u << 5,
    Battery          = 1u << 6,
    AdaptiveTriggers = 1u << 7,   // DualSense - см. Gamepad::DualSense()
    MicLed           = 1u << 8,   // DualSense - светодиод кнопки Mute
};

inline constexpr uint32_t operator|(GamepadFeature a, GamepadFeature b) { return (uint32_t)a | (uint32_t)b; }
inline constexpr uint32_t operator|(uint32_t a, GamepadFeature b)       { return a | (uint32_t)b; }
inline constexpr uint32_t& operator|=(uint32_t& a, GamepadFeature b)    { return a |= (uint32_t)b; }

// Подпись на кнопке ромба (для выбора иконки подсказки).
enum class ButtonLabel : uint8_t {
    None,
    A, B, X, Y,
    Cross, Circle, Square, Triangle,
};

enum class BatteryState : uint8_t {
    Unknown,
    Wired,          // питание по проводу, без батареи
    Discharging,
    Charging,
    Full,
};

struct GamepadBattery {
    BatteryState state = BatteryState::Unknown;
    float        level = -1.0f;      // [0, 1]; < 0 - неизвестно
};

// Касание тачпада. position - [0, 1] от ЛЕВОГО ВЕРХНЕГО угла (Y вниз, как у мыши).
struct GamepadTouch {
    bool       down = false;
    uint8_t    id   = 0;             // меняется при каждом новом касании
    Math::Vec2 position{};
};
inline constexpr int kMaxGamepadTouches = 2;

struct GamepadInfo {
    GamepadFamily     family     = GamepadFamily::Unknown;
    GamepadModel      model      = GamepadModel::Unknown;
    GamepadConnection connection = GamepadConnection::Unknown;
    GamepadBackend    backend    = GamepadBackend::Generic;
    uint16_t          vendorId   = 0;      // USB VID/PID (0 - неизвестно)
    uint16_t          productId  = 0;
    uint32_t          features   = 0;      // GamepadFeature
    std::string       name;                // "DualSense Wireless Controller"

    bool Has(GamepadFeature f) const { return (features & (uint32_t)f) != 0; }
};

} // namespace Fire2D::Input
