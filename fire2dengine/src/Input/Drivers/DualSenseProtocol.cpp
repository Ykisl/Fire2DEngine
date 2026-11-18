#include "Fire2D/Input/Drivers/DualSenseProtocol.h"

#include "Fire2D/IO/Crc32.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Fire2D::Input::DualSenseProtocol {

namespace {

constexpr float kDeg2Rad = 3.14159265358979f / 180.0f;

int16_t S16(const uint8_t* p) { return int16_t(uint16_t(p[0]) | uint16_t(p[1]) << 8); }
uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t U32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

float StickAxis(uint8_t v) {
    return std::clamp((float(v) - 128.0f) / 127.0f, -1.0f, 1.0f);
}

uint8_t ToByte(float v) {
    return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
}

// Крестовина: 0 = вверх, далее по часовой, 8+ = отпущена.
uint32_t HatButtons(uint8_t hat) {
    static constexpr uint32_t kUp = ButtonBit(GamepadButton::DPadUp);
    static constexpr uint32_t kDown = ButtonBit(GamepadButton::DPadDown);
    static constexpr uint32_t kLeft = ButtonBit(GamepadButton::DPadLeft);
    static constexpr uint32_t kRight = ButtonBit(GamepadButton::DPadRight);
    switch (hat) {
        case 0: return kUp;
        case 1: return kUp | kRight;
        case 2: return kRight;
        case 3: return kDown | kRight;
        case 4: return kDown;
        case 5: return kDown | kLeft;
        case 6: return kLeft;
        case 7: return kUp | kLeft;
    }
    return 0;
}

// Байты кнопок 0..2 (ромб+крестовина, плечи/стики/меню, PS/тачпад/Mute/Edge).
uint32_t Buttons(const uint8_t* b, bool full) {
    using B = GamepadButton;
    uint32_t r = HatButtons(b[0] & 0x0F);
    if (b[0] & 0x10) r |= ButtonBit(B::West);     // Square
    if (b[0] & 0x20) r |= ButtonBit(B::South);    // Cross
    if (b[0] & 0x40) r |= ButtonBit(B::East);     // Circle
    if (b[0] & 0x80) r |= ButtonBit(B::North);    // Triangle
    if (b[1] & 0x01) r |= ButtonBit(B::LeftShoulder);
    if (b[1] & 0x02) r |= ButtonBit(B::RightShoulder);
    // 0x04 / 0x08 - цифровые L2/R2: кнопки триггеров Gamepad выводит из осей.
    if (b[1] & 0x10) r |= ButtonBit(B::Back);     // Create
    if (b[1] & 0x20) r |= ButtonBit(B::Start);    // Options
    if (b[1] & 0x40) r |= ButtonBit(B::LeftStick);
    if (b[1] & 0x80) r |= ButtonBit(B::RightStick);
    if (b[2] & 0x01) r |= ButtonBit(B::Guide);    // PS
    if (b[2] & 0x02) r |= ButtonBit(B::Touchpad);
    if (full) {
        // В коротком BT-репорте старшие биты байта 2 - счётчик.
        if (b[2] & 0x04) r |= ButtonBit(B::Misc1);        // Mute
        if (b[2] & 0x10) r |= ButtonBit(B::LeftFn);       // Edge
        if (b[2] & 0x20) r |= ButtonBit(B::RightFn);
        if (b[2] & 0x40) r |= ButtonBit(B::LeftPaddle1);
        if (b[2] & 0x80) r |= ButtonBit(B::RightPaddle1);
    }
    return r;
}

void ParseSticks(const uint8_t* s, GamepadState& st) {
    st.axes[(int)GamepadAxis::LeftX]  =  StickAxis(s[0]);
    st.axes[(int)GamepadAxis::LeftY]  = -StickAxis(s[1]);    // репорт: Y вниз
    st.axes[(int)GamepadAxis::RightX] =  StickAxis(s[2]);
    st.axes[(int)GamepadAxis::RightY] = -StickAxis(s[3]);
}

// Полное состояние (USB 0x01 с байта 1, BT 0x31 с байта 2); s - минимум 54 байта.
void ParseFull(const uint8_t* s, const Calibration& cal, GamepadState& st) {
    ParseSticks(s, st);
    st.axes[(int)GamepadAxis::LeftTrigger]  = s[4] / 255.0f;
    st.axes[(int)GamepadAxis::RightTrigger] = s[5] / 255.0f;
    st.buttons = Buttons(s + 7, true);

    float g[3], a[3];
    for (int i = 0; i < 3; ++i) {
        g[i] = (float(S16(s + 15 + i * 2)) - cal.gyroBias[i]) * cal.gyroScale[i] * kDeg2Rad;
        a[i] = (float(S16(s + 21 + i * 2)) - cal.accelBias[i]) * cal.accelScale[i];
    }
    st.gyro  = { g[0], g[1], g[2] };
    st.accel = { a[0], a[1], a[2] };

    for (int i = 0; i < kMaxGamepadTouches; ++i) {
        const uint8_t  c = s[32 + i * 4];
        const uint8_t* d = s + 33 + i * 4;
        GamepadTouch& t = st.touches[i];
        t.down = (c & 0x80) == 0;
        t.id   = c & 0x7F;
        const int x = d[0] | (d[1] & 0x0F) << 8;
        const int y = (d[1] >> 4) | d[2] << 4;
        t.position = { std::clamp(float(x) / float(kTouchpadWidth - 1), 0.0f, 1.0f),
                       std::clamp(float(y) / float(kTouchpadHeight - 1), 0.0f, 1.0f) };
    }

    const uint8_t bat = s[52];
    const float level = std::min((bat & 0x0F) * 10 + 5, 100) / 100.0f;
    switch (bat >> 4) {
        case 0x0: st.battery = { BatteryState::Discharging, level }; break;
        case 0x1: st.battery = { BatteryState::Charging,    level }; break;
        case 0x2: st.battery = { BatteryState::Full,        1.0f  }; break;
        default:  st.battery = { BatteryState::Unknown,     -1.0f }; break;   // ошибка напряжения/температуры
    }
}

// Короткий BT-репорт 0x01 (с байта 1): стики, кнопки, триггеры.
void ParseSimple(const uint8_t* s, GamepadState& st) {
    ParseSticks(s, st);
    st.buttons = Buttons(s + 4, false);
    st.axes[(int)GamepadAxis::LeftTrigger]  = s[7] / 255.0f;
    st.axes[(int)GamepadAxis::RightTrigger] = s[8] / 255.0f;
}

// Маска зон [start..9] и 3-битные значения по зонам (эффекты 0x21 / 0x26).
void FillZones(TriggerEffectData& e, int start, int value) {
    uint32_t values = 0;
    uint16_t active = 0;
    for (int i = start; i < 10; ++i) {
        values |= uint32_t(value & 0x07) << (3 * i);
        active |= uint16_t(1u << i);
    }
    e[1] = uint8_t(active);
    e[2] = uint8_t(active >> 8);
    e[3] = uint8_t(values);
    e[4] = uint8_t(values >> 8);
    e[5] = uint8_t(values >> 16);
    e[6] = uint8_t(values >> 24);
}

} // namespace

Calibration ParseCalibration(const uint8_t* data, size_t size) {
    Calibration cal;    // заводские номиналы
    if (!data || size < 35 || data[0] != kFeatureCalibration) return cal;

    const int16_t bias[3]  = { S16(data + 1), S16(data + 3), S16(data + 5) };      // pitch, yaw, roll
    const int16_t plus[3]  = { S16(data + 7), S16(data + 11), S16(data + 15) };
    const int16_t minus[3] = { S16(data + 9), S16(data + 13), S16(data + 17) };
    const float   speed    = float(S16(data + 19)) + float(S16(data + 21));

    Calibration c;
    bool gyroOk = speed > 0.0f;
    for (int i = 0; i < 3 && gyroOk; ++i) {
        const float denom = std::fabs(float(plus[i]) - bias[i]) + std::fabs(float(minus[i]) - bias[i]);
        if (denom <= 0.0f) { gyroOk = false; break; }
        c.gyroBias[i]  = bias[i];
        c.gyroScale[i] = speed / denom;
        // Номинал ~0.061 град/с на единицу; на порядок в сторону - мусор.
        if (c.gyroScale[i] < 0.006f || c.gyroScale[i] > 0.6f) gyroOk = false;
    }

    bool accelOk = true;
    for (int i = 0; i < 3; ++i) {
        const float p = S16(data + 23 + i * 4);
        const float m = S16(data + 25 + i * 4);
        const float range = p - m;                 // диапазон -1g..+1g
        if (range < 2000.0f || range > 60000.0f) { accelOk = false; break; }
        c.accelBias[i]  = p - range * 0.5f;
        c.accelScale[i] = 2.0f / range;
    }

    if (gyroOk)  { std::copy_n(c.gyroBias, 3, cal.gyroBias);   std::copy_n(c.gyroScale, 3, cal.gyroScale); }
    if (accelOk) { std::copy_n(c.accelBias, 3, cal.accelBias); std::copy_n(c.accelScale, 3, cal.accelScale); }
    cal.valid = gyroOk && accelOk;
    return cal;
}

uint16_t ParseFirmwareUpdateVersion(const uint8_t* data, size_t size) {
    if (!data || size < 46 || data[0] != kFeatureFirmware) return 0;
    return U16(data + 44);
}

bool ParsePairingMac(const uint8_t* data, size_t size, char out[18]) {
    out[0] = '\0';
    if (!data || size < 7 || data[0] != kFeaturePairing) return false;
    bool any = false;
    for (int i = 1; i <= 6; ++i) any |= data[i] != 0;
    if (!any) return false;
    std::snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
                  data[6], data[5], data[4], data[3], data[2], data[1]);
    return true;
}

bool ParseInputReport(const uint8_t* data, size_t size, bool bluetooth,
                      const Calibration& cal, GamepadState& state, bool* crcOk) {
    if (!data || size < 1) return false;
    if (data[0] == kReportInputUsb) {
        if (!bluetooth) {
            if (size < kInputUsbSize) return false;
            ParseFull(data + 1, cal, state);
            return true;
        }
        if (size < 10) return false;
        ParseSimple(data + 1, state);
        return true;
    }
    if (data[0] == kReportInputBt) {
        if (size < kInputBtSize) return false;
        if (crcOk) *crcOk = BtCrc(0xA1, data, kInputBtSize - 4) == U32(data + kInputBtSize - 4);
        ParseFull(data + 2, cal, state);
        return true;
    }
    return false;
}

void BuildCommon(const GamepadOutput& out, bool vibrationV2, uint8_t c[kCommonSize]) {
    std::memset(c, 0, kCommonSize);
    // valid_flag0: вибрация (совместимая - для старых прошивок) + отключить
    // аудио-хаптику + эффекты обоих триггеров.
    c[0] = 0x02 | 0x04 | 0x08 | (vibrationV2 ? 0x00 : 0x01);
    // valid_flag1: светодиод Mute + лайтбар + индикатор игрока.
    c[1] = 0x01;
    if (out.hasLight)      c[1] |= 0x04;
    if (out.hasPlayerLeds) c[1] |= 0x10;
    c[2] = ToByte(out.rumbleHigh);       // правый мотор - лёгкий
    c[3] = ToByte(out.rumbleLow);        // левый мотор - тяжёлый
    c[8] = uint8_t(out.micLed);
    std::memcpy(c + 10, out.rightTrigger.data(), 11);
    std::memcpy(c + 21, out.leftTrigger.data(), 11);
    if (vibrationV2) c[38] |= 0x04;      // valid_flag2: вибрация v2
    c[43] = out.playerLeds & 0x1F;
    c[44] = out.lightR;
    c[45] = out.lightG;
    c[46] = out.lightB;
}

void BuildLightbarReset(uint8_t c[kCommonSize]) {
    std::memset(c, 0, kCommonSize);
    c[38] = 0x02;    // valid_flag2: управление настройкой лайтбара
    c[41] = 0x02;    // lightbar_setup: погасить (конец синей анимации BT)
}

size_t WrapOutputReport(const uint8_t common[kCommonSize], bool bluetooth, uint8_t* r, size_t capacity) {
    if (bluetooth) {
        if (capacity < kOutputBtSize) return 0;
        std::memset(r, 0, kOutputBtSize);
        r[0] = kReportOutputBt;
        r[1] = 0x02;                     // EnableHID: состояние с байта 2
        std::memcpy(r + 2, common, kCommonSize);
        const uint32_t crc = BtCrc(0xA2, r, kOutputBtSize - 4);
        r[74] = uint8_t(crc);
        r[75] = uint8_t(crc >> 8);
        r[76] = uint8_t(crc >> 16);
        r[77] = uint8_t(crc >> 24);
        return kOutputBtSize;
    }
    if (capacity < kOutputUsbSize) return 0;
    r[0] = kReportOutputUsb;
    std::memcpy(r + 1, common, kCommonSize);
    return kOutputUsbSize;
}

uint32_t BtCrc(uint8_t seed, const uint8_t* data, size_t size) {
    IO::Crc32 crc;
    crc.Update(&seed, 1);
    crc.Update(data, size);
    return crc.Final();
}

TriggerEffectData EffectOff() { return kTriggerEffectOff; }

TriggerEffectData EffectFeedback(int startZone, int strength) {
    startZone = std::clamp(startZone, 0, 9);
    strength  = std::clamp(strength, 0, 8);
    if (strength == 0) return EffectOff();
    TriggerEffectData e{};
    e[0] = 0x21;
    FillZones(e, startZone, strength - 1);
    return e;
}

TriggerEffectData EffectWeapon(int startZone, int endZone, int strength) {
    startZone = std::clamp(startZone, 2, 7);
    endZone   = std::clamp(endZone, startZone + 1, 8);
    strength  = std::clamp(strength, 0, 8);
    if (strength == 0) return EffectOff();
    const uint16_t zones = uint16_t(1u << startZone | 1u << endZone);
    TriggerEffectData e{};
    e[0] = 0x25;
    e[1] = uint8_t(zones);
    e[2] = uint8_t(zones >> 8);
    e[3] = uint8_t(strength - 1);
    return e;
}

TriggerEffectData EffectVibration(int startZone, int amplitude, int frequency) {
    startZone = std::clamp(startZone, 0, 9);
    amplitude = std::clamp(amplitude, 0, 8);
    frequency = std::clamp(frequency, 0, 255);
    if (amplitude == 0 || frequency == 0) return EffectOff();
    TriggerEffectData e{};
    e[0] = 0x26;
    FillZones(e, startZone, amplitude - 1);
    e[9] = uint8_t(frequency);
    return e;
}

} // namespace Fire2D::Input::DualSenseProtocol
