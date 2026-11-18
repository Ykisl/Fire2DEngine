#include "Fire2D/Input/Gamepad.h"

#include "Fire2D/Input/Drivers/DualSenseProtocol.h"
#include "Fire2D/Input/GamepadDb.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Input {
using namespace Math;

namespace {

constexpr uint32_t kTriggerBits =
    ButtonBit(GamepadButton::LeftTrigger) | ButtonBit(GamepadButton::RightTrigger);

const GamepadTouch kNoTouch{};

bool ValidButton(GamepadButton b) { return b < GamepadButton::Count; }

// Радиальная deadzone с перемасштабированием: [min, max] -> [0, 1].
Vec2 ProcessStick(Vec2 v, float dzMin, float dzMax) {
    const float mag = std::sqrt(v.x * v.x + v.y * v.y);
    if (mag <= dzMin || mag <= 0.0f) return { 0.0f, 0.0f };
    const float span = std::max(dzMax - dzMin, 1e-4f);
    const float t = std::min((mag - dzMin) / span, 1.0f);
    return v * (t / mag);
}

uint8_t ColorByte(float v) {
    return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
}

} // namespace

// =========================================================================
// TriggerEffect
// =========================================================================

TriggerEffect TriggerEffect::Off() { return {}; }

TriggerEffect TriggerEffect::Feedback(int startZone, int strength) {
    return { DualSenseProtocol::EffectFeedback(startZone, strength) };
}

TriggerEffect TriggerEffect::Weapon(int startZone, int endZone, int strength) {
    return { DualSenseProtocol::EffectWeapon(startZone, endZone, strength) };
}

TriggerEffect TriggerEffect::Vibration(int startZone, int amplitude, int frequency) {
    return { DualSenseProtocol::EffectVibration(startZone, amplitude, frequency) };
}

TriggerEffect TriggerEffect::Raw(const TriggerEffectData& bytes) { return { bytes }; }

// =========================================================================
// DualSenseControls
// =========================================================================

void DualSenseControls::SetLeftTriggerEffect(const TriggerEffect& e) {
    if (m_Pad.m_Output.leftTrigger == e.data) return;
    m_Pad.m_Output.leftTrigger = e.data;
    m_Pad.PushOutput();
}

void DualSenseControls::SetRightTriggerEffect(const TriggerEffect& e) {
    if (m_Pad.m_Output.rightTrigger == e.data) return;
    m_Pad.m_Output.rightTrigger = e.data;
    m_Pad.PushOutput();
}

void DualSenseControls::SetMicLed(MicLed mode) {
    if (m_Pad.m_Output.micLed == mode) return;
    m_Pad.m_Output.micLed = mode;
    m_Pad.PushOutput();
}

TriggerEffect DualSenseControls::LeftTriggerEffect()  const { return { m_Pad.m_Output.leftTrigger }; }
TriggerEffect DualSenseControls::RightTriggerEffect() const { return { m_Pad.m_Output.rightTrigger }; }
MicLed        DualSenseControls::GetMicLed() const          { return m_Pad.m_Output.micLed; }
bool          DualSenseControls::IsEdge() const             { return m_Pad.m_Info.model == GamepadModel::DualSenseEdge; }

// =========================================================================
// Gamepad
// =========================================================================

bool Gamepad::IsDown(GamepadButton b) const {
    return ValidButton(b) && (m_Down & ButtonBit(b)) != 0;
}

bool Gamepad::IsPressed(GamepadButton b) const {
    return ValidButton(b) && (m_Pressed & ButtonBit(b)) != 0;
}

bool Gamepad::IsReleased(GamepadButton b) const {
    return ValidButton(b) && (m_Released & ButtonBit(b)) != 0;
}

GamepadButton Gamepad::AnyPressed() const {
    if (m_Pressed == 0) return GamepadButton::Count;
    for (int i = 0; i < (int)GamepadButton::Count; ++i)
        if (m_Pressed & (1u << i)) return (GamepadButton)i;
    return GamepadButton::Count;
}

float Gamepad::RawAxis(GamepadAxis a) const {
    if (!IsConnected() || a >= GamepadAxis::Count) return 0.0f;
    return m_State.axes[(int)a];
}

Vec2 Gamepad::RawLeftStick() const {
    return { RawAxis(GamepadAxis::LeftX), RawAxis(GamepadAxis::LeftY) };
}

Vec2 Gamepad::RawRightStick() const {
    return { RawAxis(GamepadAxis::RightX), RawAxis(GamepadAxis::RightY) };
}

Vec2 Gamepad::LeftStick() const {
    return ProcessStick(RawLeftStick(), stickDeadzoneMin, stickDeadzoneMax);
}

Vec2 Gamepad::RightStick() const {
    return ProcessStick(RawRightStick(), stickDeadzoneMin, stickDeadzoneMax);
}

float Gamepad::LeftTrigger() const  { return std::clamp(RawAxis(GamepadAxis::LeftTrigger), 0.0f, 1.0f); }
float Gamepad::RightTrigger() const { return std::clamp(RawAxis(GamepadAxis::RightTrigger), 0.0f, 1.0f); }

float Gamepad::Axis(GamepadAxis a) const {
    switch (a) {
        case GamepadAxis::LeftX:        return LeftStick().x;
        case GamepadAxis::LeftY:        return LeftStick().y;
        case GamepadAxis::RightX:       return RightStick().x;
        case GamepadAxis::RightY:       return RightStick().y;
        case GamepadAxis::LeftTrigger:  return LeftTrigger();
        case GamepadAxis::RightTrigger: return RightTrigger();
        case GamepadAxis::Count:        break;
    }
    return 0.0f;
}

Vec2 Gamepad::DPad() const {
    return { float(IsDown(GamepadButton::DPadRight)) - float(IsDown(GamepadButton::DPadLeft)),
             float(IsDown(GamepadButton::DPadUp))    - float(IsDown(GamepadButton::DPadDown)) };
}

Vec3 Gamepad::Gyro() const          { return IsConnected() ? m_State.gyro : Vec3{ 0, 0, 0 }; }
Vec3 Gamepad::GyroDelta() const     { return IsConnected() ? m_GyroDelta : Vec3{ 0, 0, 0 }; }
Vec3 Gamepad::Accelerometer() const { return IsConnected() ? m_State.accel : Vec3{ 0, 0, 0 }; }

const GamepadTouch& Gamepad::Touch(int index) const {
    if (!IsConnected() || index < 0 || index >= kMaxGamepadTouches) return kNoTouch;
    return m_State.touches[index];
}

GamepadBattery Gamepad::Battery() const {
    return IsConnected() ? m_State.battery : GamepadBattery{};
}

void Gamepad::SetRumble(float low, float high, float duration) {
    low  = std::clamp(low, 0.0f, 1.0f);
    high = std::clamp(high, 0.0f, 1.0f);
    m_RumbleTimer = (duration > 0.0f && (low > 0.0f || high > 0.0f)) ? duration : 0.0f;
    if (m_Output.rumbleLow == low && m_Output.rumbleHigh == high) return;
    m_Output.rumbleLow  = low;
    m_Output.rumbleHigh = high;
    PushOutput();
}

void Gamepad::SetLightColor(Color c) {
    const uint8_t r = ColorByte(c.r), g = ColorByte(c.g), b = ColorByte(c.b);
    if (m_Output.hasLight && m_Output.lightR == r && m_Output.lightG == g && m_Output.lightB == b) return;
    m_Output.hasLight = true;
    m_Output.lightR = r;
    m_Output.lightG = g;
    m_Output.lightB = b;
    PushOutput();
}

void Gamepad::SetPlayerLeds(uint8_t mask) {
    if (m_Output.hasPlayerLeds && m_Output.playerLeds == mask) return;
    m_Output.hasPlayerLeds = true;
    m_Output.playerLeds = mask;
    PushOutput();
}

void Gamepad::SetPlayerIndex(int index) {
    SetPlayerLeds(GamepadDb::PlayerLedPattern(m_Info.model, index));
}

ButtonLabel Gamepad::Label(GamepadButton b) const {
    return GamepadDb::Label(m_Info.family, b);
}

const char* Gamepad::ButtonName(GamepadButton b) const {
    return GamepadDb::ButtonName(m_Info.family, m_Info.model, b);
}

GamepadButton Gamepad::ConfirmButton() const { return GamepadDb::ConfirmButton(m_Info.family); }
GamepadButton Gamepad::CancelButton() const  { return GamepadDb::CancelButton(m_Info.family); }

DualSenseControls* Gamepad::DualSense() {
    return IsConnected() && m_Info.Has(GamepadFeature::AdaptiveTriggers) ? &m_DualSense : nullptr;
}

bool Gamepad::LastRawReport(std::vector<uint8_t>& out) const {
    out.clear();
    return m_Device && m_Device->LastRawReport(out);
}

GamepadDeviceStats Gamepad::Stats() const {
    return m_Device ? m_Device->Stats() : GamepadDeviceStats{};
}

// -------------------------------------------------------------------------

void Gamepad::Attach(std::shared_ptr<IGamepadDevice> device) {
    m_Device = std::move(device);
    m_Info   = m_Device->Info();
    m_LastIdentity = m_Device->Identity();
    m_State  = {};
    m_Down = m_Prev = m_Pressed = m_Released = 0;
    m_GyroDelta = {};
    m_ConnectedThisFrame = true;

    // Новое устройство получает чистый выход: без вибрации, триггеры свободны,
    // индикатор и лайтбар - по номеру слота (как консоль). Игра перекрывает.
    m_Output = {};
    m_RumbleTimer = 0.0f;
    if (m_Info.Has(GamepadFeature::PlayerLeds)) {
        m_Output.hasPlayerLeds = true;
        m_Output.playerLeds = GamepadDb::PlayerLedPattern(m_Info.model, m_Slot);
    }
    if (m_Info.Has(GamepadFeature::Light)) {
        m_Output.hasLight = true;
        GamepadDb::PlayerLightColor(m_Slot, m_Output.lightR, m_Output.lightG, m_Output.lightB);
    }
    m_Device->SetOutput(m_Output);
}

void Gamepad::Detach() {
    m_Device.reset();
    m_State = {};
    m_Down = m_Prev = m_Pressed = m_Released = 0;
    m_GyroDelta = {};
    m_Activity = false;
    m_RumbleTimer = 0.0f;
    m_DisconnectedThisFrame = true;
}

void Gamepad::ClearFrameFlags() {
    m_ConnectedThisFrame = m_DisconnectedThisFrame = false;
    if (!m_Device) m_Pressed = m_Released = 0;
}

void Gamepad::Update(float dt) {
    if (!m_Device) return;

    GamepadFrame f;
    m_Device->Snapshot(f);
    m_State = f.state;

    uint32_t down = f.state.buttons & ~kTriggerBits;
    if (m_State.axes[(int)GamepadAxis::LeftTrigger]  >= triggerPressPoint) down |= ButtonBit(GamepadButton::LeftTrigger);
    if (m_State.axes[(int)GamepadAxis::RightTrigger] >= triggerPressPoint) down |= ButtonBit(GamepadButton::RightTrigger);

    m_Prev     = m_Down;
    m_Down     = down;
    m_Pressed  = (down & ~m_Prev) | (f.pressed & ~kTriggerBits);
    m_Released = (~down & m_Prev) | (f.released & ~kTriggerBits);
    m_GyroDelta = f.hasGyroDelta ? f.gyroDelta : m_State.gyro * dt;

    m_Activity = m_Pressed != 0 ||
                 LeftStick().x != 0.0f || LeftStick().y != 0.0f ||
                 RightStick().x != 0.0f || RightStick().y != 0.0f ||
                 LeftTrigger() > 0.2f || RightTrigger() > 0.2f;

    if (m_RumbleTimer > 0.0f) {
        m_RumbleTimer -= dt;
        if (m_RumbleTimer <= 0.0f) SetRumble(0.0f, 0.0f);
    }
}

void Gamepad::PushOutput() {
    if (m_Device) m_Device->SetOutput(m_Output);
}

} // namespace Fire2D::Input
