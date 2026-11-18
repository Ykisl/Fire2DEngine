#pragma once

// Источник данных геймпада: то, что отдаёт бэкенд (HID-драйвер, XInput, GLFW)
// или игра сама (Input::ConnectVirtualGamepad - тесты, повторы, сетевой ввод).
// Gamepad (слот) поверх устройства считает защёлки, deadzone, таймеры вибрации.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/GamepadTypes.h"
#include "Fire2D/Math/Vec3.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Fire2D::Input {

// Сырое состояние: оси нормализованы, БЕЗ deadzone. Кнопки LeftTrigger /
// RightTrigger устройство не ставит - Gamepad выводит их из осей (press point).
struct GamepadState {
    uint32_t       buttons = 0;                                 // ButtonBit(...)
    float          axes[(int)GamepadAxis::Count] = {};          // стики [-1,1] Y вверх, триггеры [0,1]
    Math::Vec3     gyro{};                                      // рад/с: X вправо, Y вверх, Z к игроку
    Math::Vec3     accel{};                                     // g (в покое |accel| ~ 1)
    GamepadTouch   touches[kMaxGamepadTouches]{};
    GamepadBattery battery{};
};

// Кадр устройства: состояние + события между двумя кадрами (их ловит поток
// чтения на частоте устройства - короткое нажатие между кадрами не теряется).
struct GamepadFrame {
    GamepadState state;
    uint32_t     pressed  = 0;        // кнопки, нажатые хотя бы раз с прошлого кадра
    uint32_t     released = 0;        // ... отпущенные
    Math::Vec3   gyroDelta{};         // рад - интеграл gyro за кадр (точнее gyro * dt)
    bool         hasGyroDelta = false;
};

// Эффект адаптивного триггера DualSense: 11 байт протокола.
// Фабрики - TriggerEffect (Fire2D/Input/DualSense.h).
using TriggerEffectData = std::array<uint8_t, 11>;
inline constexpr TriggerEffectData kTriggerEffectOff = { 0x05 };

enum class MicLed : uint8_t { Off = 0, On = 1, Pulse = 2 };

// Желаемый выход: всё, что умеет любой поддерживаемый геймпад. Устройство
// применяет то, что поддерживает, остальное игнорирует.
struct GamepadOutput {
    float             rumbleLow  = 0.0f;   // [0,1] тяжёлый мотор (левый)
    float             rumbleHigh = 0.0f;   // [0,1] лёгкий мотор (правый)
    bool              hasLight   = false;
    uint8_t           lightR = 0, lightG = 0, lightB = 0;
    bool              hasPlayerLeds = false;
    uint8_t           playerLeds = 0;      // битовая маска светодиодов
    MicLed            micLed     = MicLed::Off;
    TriggerEffectData leftTrigger  = kTriggerEffectOff;
    TriggerEffectData rightTrigger = kTriggerEffectOff;

    bool operator==(const GamepadOutput&) const = default;
};

struct GamepadDeviceStats {
    float    reportsPerSecond = 0.0f;   // частота входных репортов (HID)
    uint32_t badReports       = 0;      // отброшенные (CRC и т.п.)
    uint32_t outputReports    = 0;      // отправленные выходные репорты (вибрация, LED, триггеры)
    uint32_t outputErrors     = 0;      // из них не принятые устройством
};

class FIRE2D_EXPORT IGamepadDevice {
public:
    virtual ~IGamepadDevice() = default;

    // Описание. До IsReady() - предварительное: backend, vendorId, productId.
    virtual const GamepadInfo& Info() const = 0;
    // Устойчивый ключ устройства (серийник / MAC / путь): переподключённый
    // геймпад возвращается в свой прежний слот.
    virtual std::string Identity() const = 0;
    // false - ещё инициализируется (HID: калибровка в потоке устройства).
    virtual bool IsReady() const { return true; }
    // false - отключено; слот освобождается.
    virtual bool IsAlive() const = 0;

    // Главный поток, раз в кадр.
    virtual void Snapshot(GamepadFrame& out) = 0;
    // Главный поток, при изменении. Устройство отправляет, когда может.
    virtual void SetOutput(const GamepadOutput& /*out*/) {}

    // Отладка: последний сырой входной репорт (HID) и статистика.
    virtual bool LastRawReport(std::vector<uint8_t>& /*out*/) const { return false; }
    virtual GamepadDeviceStats Stats() const { return {}; }
};

} // namespace Fire2D::Input
