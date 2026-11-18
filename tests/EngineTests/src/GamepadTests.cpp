// Геймпады: база моделей (VID/PID, подписи, индикатор игрока, GUID GLFW),
// протокол DualSense (разбор репортов, калибровка, сборка выхода, CRC,
// эффекты триггеров) и логика слотов поверх виртуальных устройств (защёлки,
// deadzone, вибрация с длительностью, "текущий" геймпад, переподключение).
// Всё headless: железо не нужно.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Input/Drivers/DualSenseProtocol.h>
#include <Fire2D/Input/GamepadDb.h>
#include <Fire2D/Input/Input.h>

#include <cmath>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Input;
namespace DS = Fire2D::Input::DualSenseProtocol;

namespace {

constexpr float kDeg2Rad = 3.14159265358979f / 180.0f;

bool Has(uint32_t buttons, GamepadButton b) { return (buttons & ButtonBit(b)) != 0; }

void Put16(uint8_t* p, int v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }

// Полное состояние DualSense (смещения от начала блока состояния).
void FillState(uint8_t* s) {
    s[0] = 255; s[1] = 0;            // левый стик: вправо, вверх (репорт: Y вниз)
    s[2] = 0;   s[3] = 255;          // правый: влево, вниз
    s[4] = 255; s[5] = 0;            // L2 до упора, R2 отпущен
    s[7] = 0x02 | 0x20 | 0x80;       // крестовина вправо, Cross, Triangle
    s[8] = 0x01 | 0x20 | 0x80;       // L1, Options, R3
    s[9] = 0x01 | 0x04;              // PS, Mute
    Put16(s + 15, 1000); Put16(s + 17, -2000); Put16(s + 19, 0);       // гироскоп
    Put16(s + 21, 8192); Put16(s + 23, 0);     Put16(s + 25, -8192);   // акселерометр
    s[32] = 0x05;                    // касание 1: id 5, нажато (бит 7 = 0)
    const int x = 960, y = 540;
    s[33] = uint8_t(x & 0xFF);
    s[34] = uint8_t((x >> 8) & 0x0F) | uint8_t((y & 0x0F) << 4);
    s[35] = uint8_t(y >> 4);
    s[36] = 0x80;                    // касание 2: не нажато
    s[52] = 0x15;                    // заряжается, уровень 5 -> 55%
}

void CheckFullState(const GamepadState& st, const char* what) {
    std::printf("    [%s]\n", what);
    CHECK_NEAR(st.axes[(int)GamepadAxis::LeftX], 1.0f, 1e-5f);
    CHECK_NEAR(st.axes[(int)GamepadAxis::LeftY], 1.0f, 0.01f);      // Y перевёрнут: вверх = +
    CHECK_NEAR(st.axes[(int)GamepadAxis::RightX], -1.0f, 1e-5f);
    CHECK_NEAR(st.axes[(int)GamepadAxis::RightY], -1.0f, 0.01f);
    CHECK_NEAR(st.axes[(int)GamepadAxis::LeftTrigger], 1.0f, 1e-5f);
    CHECK_NEAR(st.axes[(int)GamepadAxis::RightTrigger], 0.0f, 1e-5f);
    CHECK(Has(st.buttons, GamepadButton::DPadRight));
    CHECK(!Has(st.buttons, GamepadButton::DPadUp));
    CHECK(Has(st.buttons, GamepadButton::South));     // Cross
    CHECK(Has(st.buttons, GamepadButton::North));     // Triangle
    CHECK(!Has(st.buttons, GamepadButton::East));
    CHECK(Has(st.buttons, GamepadButton::LeftShoulder));
    CHECK(Has(st.buttons, GamepadButton::Start));     // Options
    CHECK(Has(st.buttons, GamepadButton::RightStick));
    CHECK(Has(st.buttons, GamepadButton::Guide));     // PS
    CHECK(Has(st.buttons, GamepadButton::Misc1));     // Mute
    CHECK(!Has(st.buttons, GamepadButton::Touchpad));
    CHECK(!Has(st.buttons, GamepadButton::LeftTrigger));   // кнопки триггеров - из осей в Gamepad
    const float gyroScale = 2000.0f / 32768.0f * kDeg2Rad;
    CHECK_NEAR(st.gyro.x, 1000 * gyroScale, 1e-4f);
    CHECK_NEAR(st.gyro.y, -2000 * gyroScale, 1e-4f);
    CHECK_NEAR(st.accel.x, 1.0f, 1e-5f);
    CHECK_NEAR(st.accel.z, -1.0f, 1e-5f);
    CHECK(st.touches[0].down);
    CHECK(st.touches[0].id == 5);
    CHECK_NEAR(st.touches[0].position.x, 960.0f / 1919.0f, 1e-4f);
    CHECK_NEAR(st.touches[0].position.y, 540.0f / 1079.0f, 1e-4f);
    CHECK(!st.touches[1].down);
    CHECK(st.battery.state == BatteryState::Charging);
    CHECK_NEAR(st.battery.level, 0.55f, 1e-5f);
}

// --- Виртуальное устройство для логики слотов ---
class FakePad final : public IGamepadDevice {
public:
    FakePad(std::string identity, GamepadModel model) : m_Identity(std::move(identity)) {
        m_Info.backend = GamepadBackend::Virtual;
        m_Info.connection = GamepadConnection::Virtual;
        m_Info.model = model;
        m_Info.family = GamepadDb::FamilyOf(model);
        m_Info.features = GamepadDb::FeaturesOf(model);
        m_Info.name = std::string("Fake ") + GamepadDb::ModelName(model);
    }
    const GamepadInfo& Info() const override { return m_Info; }
    std::string Identity() const override { return m_Identity; }
    bool IsAlive() const override { return alive; }
    void Snapshot(GamepadFrame& out) override {
        out = frame;
        frame.pressed = frame.released = 0;      // защёлки - один кадр
    }
    void SetOutput(const GamepadOutput& o) override { output = o; ++outputs; }

    GamepadFrame  frame;
    GamepadOutput output;
    int           outputs = 0;
    bool          alive = true;

private:
    GamepadInfo m_Info;
    std::string m_Identity;
};

void Step(float dt = 1.0f / 60.0f) { detail::UpdateGamepads(dt); }

// ===========================================================================

void TestDb() {
    std::optional<Test::Suite> suite;   // emplace: итог прошлой секции + заголовок новой
    suite.emplace("Gamepad: DB lookup / describe");
    const auto* ds = GamepadDb::Find(0x054C, 0x0CE6);
    CHECK(ds && ds->model == GamepadModel::DualSense);
    CHECK(GamepadDb::FamilyOf(GamepadModel::DualSense) == GamepadFamily::PlayStation);
    CHECK(GamepadDb::FamilyOf(GamepadModel::JoyConLeft) == GamepadFamily::Nintendo);
    CHECK(GamepadDb::FamilyOf(GamepadModel::XboxSeries) == GamepadFamily::Xbox);
    CHECK(GamepadDb::Find(0x1234, 0x5678) == nullptr);
    CHECK(GamepadDb::FamilyFromVendor(0x057E) == GamepadFamily::Nintendo);

    GamepadInfo info;
    info.vendorId = 0x045E; info.productId = 0x0B13;
    GamepadDb::Describe(info);
    CHECK(info.model == GamepadModel::XboxSeries);
    CHECK(info.family == GamepadFamily::Xbox);
    CHECK(info.connection == GamepadConnection::Bluetooth);
    CHECK(info.name == "Xbox Series X|S Controller");

    GamepadInfo unknownSony;
    unknownSony.vendorId = 0x054C; unknownSony.productId = 0x9999;
    unknownSony.name = "Custom";
    GamepadDb::Describe(unknownSony);
    CHECK(unknownSony.family == GamepadFamily::PlayStation);   // семейство по вендору
    CHECK(unknownSony.model == GamepadModel::Unknown);
    CHECK(unknownSony.name == "Custom");

    CHECK((GamepadDb::FeaturesOf(GamepadModel::DualSense) & (uint32_t)GamepadFeature::AdaptiveTriggers) != 0);
    CHECK((GamepadDb::FeaturesOf(GamepadModel::DualShock4) & (uint32_t)GamepadFeature::AdaptiveTriggers) == 0);
    CHECK((GamepadDb::FeaturesOf(GamepadModel::XboxOne) & (uint32_t)GamepadFeature::Gyro) == 0);

    suite.emplace("Gamepad: labels / names / confirm");
    using B = GamepadButton;
    CHECK(GamepadDb::Label(GamepadFamily::PlayStation, B::South) == ButtonLabel::Cross);
    CHECK(GamepadDb::Label(GamepadFamily::PlayStation, B::West) == ButtonLabel::Square);
    CHECK(GamepadDb::Label(GamepadFamily::Xbox, B::South) == ButtonLabel::A);
    CHECK(GamepadDb::Label(GamepadFamily::Unknown, B::North) == ButtonLabel::Y);
    CHECK(GamepadDb::Label(GamepadFamily::Nintendo, B::South) == ButtonLabel::B);   // A справа
    CHECK(GamepadDb::Label(GamepadFamily::Nintendo, B::East) == ButtonLabel::A);
    CHECK(GamepadDb::Label(GamepadFamily::Xbox, B::LeftShoulder) == ButtonLabel::None);
    CHECK(GamepadDb::ConfirmButton(GamepadFamily::Nintendo) == B::East);
    CHECK(GamepadDb::CancelButton(GamepadFamily::Nintendo) == B::South);
    CHECK(GamepadDb::ConfirmButton(GamepadFamily::PlayStation) == B::South);
    CHECK(GamepadDb::ConfirmButton(GamepadFamily::Unknown) == B::South);
    auto name = [](GamepadModel m, B b) {
        return std::string(GamepadDb::ButtonName(GamepadDb::FamilyOf(m), m, b));
    };
    CHECK(name(GamepadModel::DualSense, B::Back) == "Create");
    CHECK(name(GamepadModel::DualShock4, B::Back) == "Share");
    CHECK(name(GamepadModel::DualSense, B::LeftTrigger) == "L2");
    CHECK(name(GamepadModel::DualSense, B::South) == "Cross");
    CHECK(name(GamepadModel::XboxOne, B::Start) == "Menu");
    CHECK(name(GamepadModel::Xbox360, B::Start) == "Start");
    CHECK(name(GamepadModel::XboxSeries, B::Misc1) == "Share");
    CHECK(name(GamepadModel::SwitchPro, B::LeftTrigger) == "ZL");
    CHECK(name(GamepadModel::SwitchPro, B::Start) == "+");
    CHECK(name(GamepadModel::SwitchPro, B::Guide) == "Home");
    CHECK(name(GamepadModel::SwitchPro, B::South) == "B");
    CHECK(name(GamepadModel::Unknown, B::Guide) == "Guide");
    CHECK(std::string(GamepadDb::ButtonId(B::RightPaddle2)) == "RightPaddle2");
    bool allNamed = true;
    for (int i = 0; i < (int)B::Count; ++i)
        allNamed &= GamepadDb::ButtonId((B)i)[0] != '\0' &&
                    std::string(GamepadDb::ButtonName(GamepadFamily::Xbox, GamepadModel::XboxOne, (B)i)) != "?";
    CHECK(allNamed);

    suite.emplace("Gamepad: player LEDs");
    const uint8_t ps5[5] = { 0x04, 0x0A, 0x15, 0x1B, 0x1F };
    for (int i = 0; i < 5; ++i) CHECK(GamepadDb::PlayerLedPattern(GamepadModel::DualSense, i) == ps5[i]);
    CHECK(GamepadDb::PlayerLedPattern(GamepadModel::DualSense, -1) == 0);
    CHECK(GamepadDb::PlayerLedPattern(GamepadModel::SwitchPro, 0) == 0x1);
    CHECK(GamepadDb::PlayerLedPattern(GamepadModel::SwitchPro, 3) == 0xF);
    CHECK(GamepadDb::PlayerLedPattern(GamepadModel::XboxOne, 0) == 0);

    suite.emplace("Gamepad: GLFW GUID / browser name");
    uint16_t v = 0, p = 0;
    CHECK(GamepadDb::ParseGlfwGuid("030000004c050000e60c000000000000", v, p));
    CHECK(v == 0x054C && p == 0x0CE6);
    CHECK(GamepadDb::ParseGlfwGuid("050000007e0500000920000001800000", v, p));
    CHECK(v == 0x057E && p == 0x2009);
    CHECK(GamepadDb::IsXInputGuid("78696e70757401000000000000000000"));
    CHECK(!GamepadDb::ParseGlfwGuid("78696e70757401000000000000000000", v, p));
    CHECK(!GamepadDb::ParseGlfwGuid("0300", v, p));
    CHECK(!GamepadDb::ParseGlfwGuid("03000000zz050000e60c000000000000", v, p));
    v = p = 0;
    CHECK(GamepadDb::ParseVidPidFromName("DualSense Wireless Controller (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)", v, p));
    CHECK(v == 0x054C && p == 0x0CE6);
    CHECK(GamepadDb::ParseVidPidFromName("045e-0b13-Xbox Wireless Controller", v, p));
    CHECK(v == 0x045E && p == 0x0B13);
    CHECK(!GamepadDb::ParseVidPidFromName("Xbox 360 Controller (XInput STANDARD GAMEPAD)", v, p));
}

void TestDualSenseInput() {
    std::optional<Test::Suite> suite;   // emplace: итог прошлой секции + заголовок новой
    suite.emplace("DualSense: USB input report");
    DS::Calibration cal;    // заводские номиналы
    uint8_t usb[64] = {};
    usb[0] = DS::kReportInputUsb;
    FillState(usb + 1);
    GamepadState st;
    CHECK(DS::ParseInputReport(usb, sizeof usb, false, cal, st));
    CheckFullState(st, "usb");
    CHECK(!DS::ParseInputReport(usb, 40, false, cal, st));          // короткий USB-репорт - не наш
    uint8_t other[64] = { 0x05 };
    CHECK(!DS::ParseInputReport(other, sizeof other, false, cal, st));

    suite.emplace("DualSense: Bluetooth 0x31 + CRC");
    uint8_t bt[78] = {};
    bt[0] = DS::kReportInputBt;
    bt[1] = 0x10;
    FillState(bt + 2);
    const uint32_t crc = DS::BtCrc(0xA1, bt, 74);
    bt[74] = uint8_t(crc); bt[75] = uint8_t(crc >> 8); bt[76] = uint8_t(crc >> 16); bt[77] = uint8_t(crc >> 24);
    GamepadState stBt;
    bool crcOk = false;
    CHECK(DS::ParseInputReport(bt, sizeof bt, true, cal, stBt, &crcOk));
    CHECK(crcOk);
    CheckFullState(stBt, "bt 0x31");
    bt[10] ^= 0x01;
    CHECK(DS::ParseInputReport(bt, sizeof bt, true, cal, stBt, &crcOk));
    CHECK(!crcOk);
    // CRC32 IEEE: известный ответ для "123456789" = CBF43926 (seed - первый байт).
    CHECK(DS::BtCrc('1', reinterpret_cast<const uint8_t*>("23456789"), 8) == 0xCBF43926u);

    suite.emplace("DualSense: Bluetooth simple 0x01");
    uint8_t simple[10] = {};
    simple[0] = DS::kReportInputUsb;
    simple[1] = 128; simple[2] = 128; simple[3] = 128; simple[4] = 128;
    simple[5] = 0x08 | 0x40;     // крестовина отпущена, Circle
    simple[6] = 0x10;            // Create
    simple[7] = 0x02 | 0xFC;     // тачпад + счётчик в старших битах (не Mute/Edge!)
    simple[8] = 128;
    GamepadState stS = st;       // гироскоп/батарея не трогаются
    CHECK(DS::ParseInputReport(simple, sizeof simple, true, cal, stS));
    CHECK(Has(stS.buttons, GamepadButton::East));
    CHECK(Has(stS.buttons, GamepadButton::Back));
    CHECK(Has(stS.buttons, GamepadButton::Touchpad));
    CHECK(!Has(stS.buttons, GamepadButton::Misc1));
    CHECK(!Has(stS.buttons, GamepadButton::RightPaddle1));
    CHECK(!Has(stS.buttons, GamepadButton::South));
    CHECK((stS.buttons & (ButtonBit(GamepadButton::DPadUp) | ButtonBit(GamepadButton::DPadDown) |
                          ButtonBit(GamepadButton::DPadLeft) | ButtonBit(GamepadButton::DPadRight))) == 0);
    CHECK_NEAR(stS.axes[(int)GamepadAxis::LeftX], 0.0f, 1e-5f);
    CHECK_NEAR(stS.axes[(int)GamepadAxis::LeftTrigger], 128.0f / 255.0f, 1e-5f);
    CHECK_NEAR(stS.gyro.x, st.gyro.x, 1e-6f);
    CHECK(stS.battery.state == BatteryState::Charging);

    suite.emplace("DualSense: hat + Edge buttons");
    using B = GamepadButton;
    const uint32_t up = ButtonBit(B::DPadUp), dn = ButtonBit(B::DPadDown);
    const uint32_t lf = ButtonBit(B::DPadLeft), rt = ButtonBit(B::DPadRight);
    const uint32_t hats[9] = { up, up | rt, rt, dn | rt, dn, dn | lf, lf, up | lf, 0 };
    bool hatOk = true;
    for (int h = 0; h < 9; ++h) {
        uint8_t r[64] = { DS::kReportInputUsb };
        r[1 + 7] = uint8_t(h);
        GamepadState s;
        DS::ParseInputReport(r, sizeof r, false, cal, s);
        hatOk &= (s.buttons & (up | dn | lf | rt)) == hats[h];
    }
    CHECK(hatOk);
    uint8_t edge[64] = { DS::kReportInputUsb };
    edge[1 + 7] = 0x08;
    edge[1 + 9] = 0x10 | 0x20 | 0x40 | 0x80;
    GamepadState se;
    DS::ParseInputReport(edge, sizeof edge, false, cal, se);
    CHECK(se.buttons == (ButtonBit(B::LeftFn) | ButtonBit(B::RightFn) |
                         ButtonBit(B::LeftPaddle1) | ButtonBit(B::RightPaddle1)));

    suite.emplace("DualSense: battery states");
    auto battery = [&](uint8_t b) {
        uint8_t r[64] = { DS::kReportInputUsb };
        r[1 + 52] = b;
        GamepadState s;
        DS::ParseInputReport(r, sizeof r, false, cal, s);
        return s.battery;
    };
    CHECK(battery(0x0A).state == BatteryState::Discharging);
    CHECK_NEAR(battery(0x0A).level, 1.0f, 1e-5f);          // 10*10+5 зажато до 100%
    CHECK_NEAR(battery(0x00).level, 0.05f, 1e-5f);
    CHECK(battery(0x2A).state == BatteryState::Full);
    CHECK(battery(0xF0).state == BatteryState::Unknown);
}

void TestDualSenseCalibration() {
    std::optional<Test::Suite> suite;   // emplace: итог прошлой секции + заголовок новой
    suite.emplace("DualSense: calibration / firmware / MAC");
    uint8_t f[41] = {};
    f[0] = DS::kFeatureCalibration;
    for (int i = 0; i < 3; ++i) {
        Put16(f + 1 + i * 2, 10);            // bias
        Put16(f + 7 + i * 4, 8710);          // plus
        Put16(f + 9 + i * 4, -8690);         // minus
    }
    Put16(f + 19, 540); Put16(f + 21, 540);
    for (int i = 0; i < 3; ++i) {
        Put16(f + 23 + i * 4, 8292);         // +1g
        Put16(f + 25 + i * 4, -8092);        // -1g  -> bias 100, range 16384
    }
    const DS::Calibration cal = DS::ParseCalibration(f, sizeof f);
    CHECK(cal.valid);
    CHECK_NEAR(cal.gyroScale[0], 1080.0f / 17400.0f, 1e-6f);
    CHECK_NEAR(cal.gyroBias[1], 10.0f, 1e-6f);
    CHECK_NEAR(cal.accelBias[2], 100.0f, 1e-4f);
    CHECK_NEAR(cal.accelScale[0], 2.0f / 16384.0f, 1e-9f);

    uint8_t r[64] = { DS::kReportInputUsb };
    Put16(r + 1 + 15, 10);                   // ровно bias -> 0
    Put16(r + 1 + 17, 10 + 174);             // 174 * 1080/17400 = 10.8 град/с
    Put16(r + 1 + 21, 8292);                 // +1g
    GamepadState s;
    DS::ParseInputReport(r, sizeof r, false, cal, s);
    CHECK_NEAR(s.gyro.x, 0.0f, 1e-6f);
    CHECK_NEAR(s.gyro.y, 10.8f * kDeg2Rad, 1e-4f);
    CHECK_NEAR(s.accel.x, 1.0f, 1e-4f);

    uint8_t zero[41] = { DS::kFeatureCalibration };
    const DS::Calibration bad = DS::ParseCalibration(zero, sizeof zero);
    CHECK(!bad.valid);
    CHECK_NEAR(bad.gyroScale[0], 2000.0f / 32768.0f, 1e-7f);   // заводские номиналы
    CHECK_NEAR(bad.accelScale[0], 1.0f / 8192.0f, 1e-9f);
    CHECK(!DS::ParseCalibration(f, 20).valid);
    uint8_t wrongId[41] = { 0x06 };
    CHECK(!DS::ParseCalibration(wrongId, sizeof wrongId).valid);

    uint8_t fw[64] = { DS::kFeatureFirmware };
    fw[44] = 0x15; fw[45] = 0x02;
    CHECK(DS::ParseFirmwareUpdateVersion(fw, sizeof fw) == 0x0215);
    CHECK(DS::ParseFirmwareUpdateVersion(fw, 40) == 0);

    uint8_t pair[20] = { DS::kFeaturePairing, 0x01, 0x02, 0x03, 0x04, 0x05, 0xAB };
    char mac[18];
    CHECK(DS::ParsePairingMac(pair, sizeof pair, mac));
    CHECK(std::string(mac) == "ab:05:04:03:02:01");
    uint8_t noMac[20] = { DS::kFeaturePairing };
    CHECK(!DS::ParsePairingMac(noMac, sizeof noMac, mac));
}

void TestDualSenseOutput() {
    std::optional<Test::Suite> suite;   // emplace: итог прошлой секции + заголовок новой
    suite.emplace("DualSense: output common block");
    GamepadOutput o;
    o.rumbleLow = 1.0f; o.rumbleHigh = 0.5f;
    o.hasLight = true; o.lightR = 10; o.lightG = 20; o.lightB = 30;
    o.hasPlayerLeds = true; o.playerLeds = 0x15;
    o.micLed = MicLed::Pulse;
    o.rightTrigger = DS::EffectFeedback(3, 8);
    uint8_t c[DS::kCommonSize];
    DS::BuildCommon(o, true, c);
    CHECK(c[0] == (0x02 | 0x04 | 0x08));        // v2: без совместимой вибрации
    CHECK(c[1] == (0x01 | 0x04 | 0x10));
    CHECK(c[2] == 128);                           // правый (лёгкий) = high
    CHECK(c[3] == 255);                           // левый (тяжёлый) = low
    CHECK(c[8] == 2);
    CHECK(std::memcmp(c + 10, o.rightTrigger.data(), 11) == 0);
    CHECK(c[21] == 0x05);                         // левый триггер - Off
    CHECK(c[38] == 0x04);
    CHECK(c[43] == 0x15);
    CHECK(c[44] == 10 && c[45] == 20 && c[46] == 30);

    GamepadOutput dark;
    DS::BuildCommon(dark, false, c);
    CHECK(c[0] == (0x01 | 0x02 | 0x04 | 0x08));  // старая прошивка: совместимая вибрация
    CHECK(c[1] == 0x01);                          // лайтбар и индикатор не трогаем
    CHECK(c[38] == 0x00);

    suite.emplace("DualSense: USB/BT wrap + lightbar reset");
    DS::BuildCommon(o, true, c);
    uint8_t usb[DS::kOutputUsbSize];
    CHECK(DS::WrapOutputReport(c, false, usb, sizeof usb) == DS::kOutputUsbSize);
    CHECK(usb[0] == 0x02);
    CHECK(std::memcmp(usb + 1, c, DS::kCommonSize) == 0);
    uint8_t bt[DS::kOutputBtSize];
    CHECK(DS::WrapOutputReport(c, true, bt, sizeof bt) == DS::kOutputBtSize);
    CHECK(bt[0] == 0x31 && bt[1] == 0x02);
    CHECK(std::memcmp(bt + 2, c, DS::kCommonSize) == 0);
    const uint32_t crc = DS::BtCrc(0xA2, bt, 74);
    CHECK(bt[74] == uint8_t(crc) && bt[75] == uint8_t(crc >> 8) &&
          bt[76] == uint8_t(crc >> 16) && bt[77] == uint8_t(crc >> 24));
    CHECK(DS::WrapOutputReport(c, true, bt, 40) == 0);           // мало места
    uint8_t reset[DS::kCommonSize];
    DS::BuildLightbarReset(reset);
    int nonZero = 0;
    for (uint8_t b : reset) nonZero += b != 0;
    CHECK(reset[38] == 0x02 && reset[41] == 0x02 && nonZero == 2);

    suite.emplace("DualSense: trigger effects");
    CHECK(DS::EffectOff()[0] == 0x05);
    const auto fb = DS::EffectFeedback(3, 8);
    CHECK(fb[0] == 0x21);
    CHECK(fb[1] == 0xF8 && fb[2] == 0x03);        // зоны 3..9
    uint32_t values = 0;
    for (int i = 3; i < 10; ++i) values |= 7u << (3 * i);
    CHECK(fb[3] == uint8_t(values) && fb[4] == uint8_t(values >> 8) &&
          fb[5] == uint8_t(values >> 16) && fb[6] == uint8_t(values >> 24));
    CHECK(DS::EffectFeedback(4, 0) == DS::EffectOff());
    CHECK(DS::EffectFeedback(-5, 20) == DS::EffectFeedback(0, 8));
    const auto wp = DS::EffectWeapon(3, 6, 8);
    CHECK(wp[0] == 0x25 && wp[1] == 0x48 && wp[2] == 0x00 && wp[3] == 7);
    CHECK(DS::EffectWeapon(0, 0, 4) == DS::EffectWeapon(2, 3, 4));
    CHECK(DS::EffectWeapon(7, 5, 2)[1] == uint8_t(1 << 7) && DS::EffectWeapon(7, 5, 2)[2] == 0x01);
    const auto vb = DS::EffectVibration(0, 8, 200);
    CHECK(vb[0] == 0x26 && vb[1] == 0xFF && vb[2] == 0x03 && vb[9] == 200);
    CHECK(DS::EffectVibration(2, 0, 100) == DS::EffectOff());
    CHECK(DS::EffectVibration(2, 3, 0) == DS::EffectOff());
    CHECK(TriggerEffect::Weapon(3, 6, 8).data == wp);
}

void TestSlots() {
    std::optional<Test::Suite> suite;   // emplace: итог прошлой секции + заголовок новой
    suite.emplace("Gamepad slots: connect / latches / deadzone");
    int connects = 0, disconnects = 0;
    const int listener = AddGamepadConnectionListener([&](Gamepad&, bool c) { (c ? connects : disconnects)++; });

    CHECK(GetGamepad(-1) != nullptr && !GetGamepad(-1)->IsConnected());
    CHECK(GetGamepad(99) != nullptr && !GetGamepad(99)->IsConnected());
    CHECK(PrimaryGamepad() != nullptr);
    const int before = GamepadCount();

    auto a = std::make_shared<FakePad>("pad-a", GamepadModel::DualSense);
    Gamepad* pa = ConnectVirtualGamepad(a);
    CHECK(pa != nullptr);
    CHECK(pa && pa->IsConnected() && pa->WasConnectedThisFrame());
    CHECK(connects == 1);
    CHECK(GamepadCount() == before + 1);
    CHECK(pa->Family() == GamepadFamily::PlayStation);
    CHECK(pa->Label(GamepadButton::South) == ButtonLabel::Cross);
    CHECK(pa->ConfirmButton() == GamepadButton::South);
    CHECK(std::string(pa->ButtonName(GamepadButton::Back)) == "Create");
    // Стартовый вывод: индикатор и лайтбар по номеру слота.
    CHECK(a->outputs == 1);
    CHECK(a->output.hasPlayerLeds && a->output.playerLeds == GamepadDb::PlayerLedPattern(GamepadModel::DualSense, pa->Slot()));
    CHECK(a->output.hasLight);
    CHECK(a->output.leftTrigger == kTriggerEffectOff);

    a->frame.state.buttons = ButtonBit(GamepadButton::South);
    Step();
    CHECK(!pa->WasConnectedThisFrame());
    CHECK(pa->IsDown(GamepadButton::South) && pa->IsPressed(GamepadButton::South));
    CHECK(pa->AnyPressed() == GamepadButton::South);
    Step();
    CHECK(pa->IsDown(GamepadButton::South) && !pa->IsPressed(GamepadButton::South));
    CHECK(pa->AnyPressed() == GamepadButton::Count);
    a->frame.state.buttons = 0;
    Step();
    CHECK(!pa->IsDown(GamepadButton::South) && pa->IsReleased(GamepadButton::South));

    // Нажатие+отпускание между кадрами: защёлки устройства.
    a->frame.pressed = a->frame.released = ButtonBit(GamepadButton::East);
    Step();
    CHECK(pa->IsPressed(GamepadButton::East) && pa->IsReleased(GamepadButton::East) && !pa->IsDown(GamepadButton::East));
    Step();
    CHECK(!pa->IsPressed(GamepadButton::East) && !pa->IsReleased(GamepadButton::East));

    // Триггеры как кнопки.
    a->frame.state.axes[(int)GamepadAxis::LeftTrigger] = 0.6f;
    a->frame.state.axes[(int)GamepadAxis::RightTrigger] = 0.4f;
    Step();
    CHECK(pa->IsPressed(GamepadButton::LeftTrigger) && !pa->IsDown(GamepadButton::RightTrigger));
    pa->triggerPressPoint = 0.3f;
    Step();
    CHECK(pa->IsPressed(GamepadButton::RightTrigger) && !pa->IsPressed(GamepadButton::LeftTrigger));
    pa->triggerPressPoint = 0.5f;
    a->frame.state.axes[(int)GamepadAxis::LeftTrigger] = 0.0f;
    a->frame.state.axes[(int)GamepadAxis::RightTrigger] = 0.0f;

    // Deadzone [0.125, 0.925] -> [0, 1].
    a->frame.state.axes[(int)GamepadAxis::LeftX] = 0.1f;
    Step();
    CHECK(pa->LeftStick().x == 0.0f && pa->RawLeftStick().x == 0.1f);
    a->frame.state.axes[(int)GamepadAxis::LeftX] = 0.525f;
    Step();
    CHECK_NEAR(pa->LeftStick().x, 0.5f, 1e-5f);
    a->frame.state.axes[(int)GamepadAxis::LeftX] = 0.95f;
    Step();
    CHECK_NEAR(pa->LeftStick().x, 1.0f, 1e-5f);
    a->frame.state.axes[(int)GamepadAxis::LeftX] = 0.0f;
    a->frame.state.buttons = ButtonBit(GamepadButton::DPadUp) | ButtonBit(GamepadButton::DPadLeft);
    Step();
    CHECK(pa->DPad().x == -1.0f && pa->DPad().y == 1.0f);
    a->frame.state.buttons = 0;

    // Гироскоп без интеграла устройства: gyro * dt.
    a->frame.state.gyro = { 1.0f, 2.0f, 0.0f };
    Step(0.5f);
    CHECK_NEAR(pa->GyroDelta().y, 1.0f, 1e-5f);
    a->frame.hasGyroDelta = true;
    a->frame.gyroDelta = { 0.0f, 0.25f, 0.0f };
    Step(0.5f);
    CHECK_NEAR(pa->GyroDelta().y, 0.25f, 1e-5f);
    a->frame.state.gyro = {};
    a->frame.hasGyroDelta = false;

    suite.emplace("Gamepad slots: output / DualSense controls");
    pa->SetRumble(1.0f, 0.5f, 0.1f);
    CHECK(a->output.rumbleLow == 1.0f && a->output.rumbleHigh == 0.5f);
    Step(0.05f);
    CHECK(a->output.rumbleLow == 1.0f);
    Step(0.06f);
    CHECK(a->output.rumbleLow == 0.0f && a->output.rumbleHigh == 0.0f);
    const int outs = a->outputs;
    pa->SetRumble(0.0f, 0.0f);
    CHECK(a->outputs == outs);                    // без изменений - не шлём
    pa->SetLightColor(Color{ 1.0f, 0.0f, 0.5f, 1.0f });
    CHECK(a->output.lightR == 255 && a->output.lightG == 0 && a->output.lightB == 128);
    pa->SetPlayerIndex(4);
    CHECK(a->output.playerLeds == 0x1F);
    DualSenseControls* ds = pa->DualSense();
    CHECK(ds != nullptr);
    if (ds) {
        ds->SetRightTriggerEffect(TriggerEffect::Weapon(3, 6, 8));
        ds->SetMicLed(MicLed::On);
        CHECK(a->output.rightTrigger == DS::EffectWeapon(3, 6, 8));
        CHECK(a->output.micLed == MicLed::On);
        CHECK(ds->RightTriggerEffect() == TriggerEffect::Weapon(3, 6, 8));
        CHECK(!ds->IsEdge());
    }

    suite.emplace("Gamepad slots: primary / reconnect");
    auto b = std::make_shared<FakePad>("pad-b", GamepadModel::SwitchPro);
    Gamepad* pb = ConnectVirtualGamepad(b);
    CHECK(pb && pb != pa);
    CHECK(pb->DualSense() == nullptr);
    CHECK(pb->ConfirmButton() == GamepadButton::East);
    CHECK(std::string(pb->ButtonName(GamepadButton::LeftShoulder)) == "L");
    b->frame.state.axes[(int)GamepadAxis::RightY] = 1.0f;
    Step();
    CHECK(PrimaryGamepad() == pb);
    b->frame.state.axes[(int)GamepadAxis::RightY] = 0.0f;
    a->frame.pressed = ButtonBit(GamepadButton::North);
    Step();
    CHECK(PrimaryGamepad() == pa);

    const int slotA = pa->Slot();
    a->alive = false;
    Step();
    CHECK(!pa->IsConnected() && pa->WasDisconnectedThisFrame());
    CHECK(disconnects == 1);
    CHECK(!pa->IsDown(GamepadButton::North) && pa->LeftStick().x == 0.0f);
    CHECK(PrimaryGamepad() == pb);                // текущий - живой
    Step();
    CHECK(!pa->WasDisconnectedThisFrame());

    // Новое устройство не занимает слот ушедшего (пока есть нетронутые).
    auto c = std::make_shared<FakePad>("pad-c", GamepadModel::XboxSeries);
    Gamepad* pc = ConnectVirtualGamepad(c);
    CHECK(pc && pc->Slot() != slotA);
    // Вернувшийся - в свой слот.
    auto a2 = std::make_shared<FakePad>("pad-a", GamepadModel::DualSense);
    Gamepad* pa2 = ConnectVirtualGamepad(a2);
    CHECK(pa2 == pa && pa2->Slot() == slotA);
    CHECK(a2->output.playerLeds == GamepadDb::PlayerLedPattern(GamepadModel::DualSense, slotA));  // вывод сброшен

    // Неживое устройство не подключается.
    auto dead = std::make_shared<FakePad>("dead", GamepadModel::Unknown);
    dead->alive = false;
    CHECK(ConnectVirtualGamepad(dead) == nullptr);
    CHECK(ConnectVirtualGamepad(nullptr) == nullptr);

    // Уборка: слоты пусты для следующих тестов.
    a2->alive = b->alive = c->alive = false;
    Step();
    CHECK(GamepadCount() == before);
    RemoveGamepadConnectionListener(listener);
    a->alive = true;
    const int disc = disconnects;
    Step();
    CHECK(disconnects == disc);                   // слушатель снят

    // Выход из игры: геймпад уходит в вид подключения - игра красила лайтбар,
    // гасила индикатор, жужжала, зажала триггер, а остаться должно "как было".
    suite.emplace("Gamepad slots: shutdown releases outputs");
    auto s = std::make_shared<FakePad>("pad-s", GamepadModel::DualSense);
    Gamepad* ps = ConnectVirtualGamepad(s);
    CHECK(ps != nullptr);
    if (ps) {
        const int slotS = ps->Slot();
        GamepadOutput def;
        def.hasPlayerLeds = true;
        def.playerLeds = GamepadDb::PlayerLedPattern(GamepadModel::DualSense, slotS);
        def.hasLight = true;
        GamepadDb::PlayerLightColor(slotS, def.lightR, def.lightG, def.lightB);
        CHECK(s->output == def);                  // при подключении - тот же вид
        ps->SetLightColor(Color{ 1.0f, 0.4f, 0.0f, 1.0f });
        ps->SetPlayerLeds(0x04);
        ps->SetRumble(1.0f, 1.0f, 5.0f);
        if (DualSenseControls* sds = ps->DualSense()) {
            sds->SetRightTriggerEffect(TriggerEffect::Weapon(3, 6, 8));
            sds->SetMicLed(MicLed::Pulse);
        }
        CHECK(!(s->output == def));
        detail::ShutdownGamepads();
        CHECK(s->output == def);                  // цвет и индикатор слота, всё остальное выключено
        CHECK(!ps->IsConnected());
    }
}

} // namespace

void RunGamepadTests() {
    TestDb();
    TestDualSenseInput();
    TestDualSenseCalibration();
    TestDualSenseOutput();
    TestSlots();
}
