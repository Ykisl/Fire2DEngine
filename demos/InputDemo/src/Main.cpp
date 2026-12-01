// InputDemo - геймпады Fire2D:
//
//   * Список слотов: имя, семейство и модель (PlayStation / Xbox / Nintendo),
//     связь (USB / Bluetooth), бэкенд (HID - свой драйвер, XInput, Generic - GLFW),
//     VID:PID, батарея, частота репортов.
//   * Выбранный геймпад: все кнопки с подписями ЭТОЙ модели (Cross / A / B...),
//     стики (серая точка - как есть, жёлтая - после deadzone), триггеры, тачпад,
//     гироскоп (интеграл - ориентация) и акселерометр.
//   * Сырой входной репорт в hex (свой HID-драйвер) - отладка протокола.
//
// Клавиши (действуют на выбранный геймпад; без поддержки - тихий no-op):
//   1 - цвет лайтбара        2 - индикатор игрока       3 - светодиод Mute
//   4 - тяжёлый мотор        5 - лёгкий мотор           8 - вибрация от триггеров
//   6 - адаптивные триггеры (Off / Feedback / Weapon / Vibration)
//   7 - сбросить ориентацию гироскопа
//   R - писать сырые репорты в файл (persistentDataPath/gamepad_raw.log)
//   V - виртуальный геймпад с клавиатуры (WASD, IJKL, Q/E, Z/C, стрелки, Enter, Backspace)
//   Tab - следующий геймпад     P - скриншот
//
// FIRE2D_INPUTDEMO_SHOT=<file.png> - снять кадр и выйти (если за секунду не
// подключился настоящий геймпад - анимированный виртуальный: вёрстка без железа).

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/Image/PngEncode.h>
#include <Fire2D/Platform/PlatformPaths.h>

#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;
using namespace Fire2D::Input;

namespace {

#if defined(__GNUC__)
std::string Format(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#endif
std::string Format(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    return buf;
}

// --- Виртуальный геймпад: клавиатура (или анимация для скриншота) ---------
// Пример Input::ConnectVirtualGamepad: своё устройство в обычный слот.
class KeyboardPad final : public IGamepadDevice {
public:
    explicit KeyboardPad(bool animate) : m_Animate(animate) {
        m_Info.backend    = GamepadBackend::Virtual;
        m_Info.connection = GamepadConnection::Virtual;
        m_Info.model      = GamepadModel::DualSense;          // подписи и возможности DualSense
        m_Info.family     = GamepadFamily::PlayStation;
        m_Info.features   = GamepadDb::FeaturesOf(m_Info.model);
        m_Info.name       = animate ? "Animated Gamepad (virtual)" : "Keyboard Gamepad (virtual)";
    }

    const GamepadInfo& Info() const override { return m_Info; }
    std::string Identity() const override { return "virtual/keyboard"; }
    bool IsAlive() const override { return alive; }

    void Snapshot(GamepadFrame& out) override {
        m_Time += 1.0f / 60.0f;
        GamepadState& s = out.state;
        auto axis = [](Key neg, Key pos) { return float(IsKeyDown(pos)) - float(IsKeyDown(neg)); };
        if (m_Animate) {
            s.axes[(int)GamepadAxis::LeftX]  = 0.8f * std::cos(m_Time);
            s.axes[(int)GamepadAxis::LeftY]  = 0.8f * std::sin(m_Time);
            s.axes[(int)GamepadAxis::RightX] = 0.08f;                     // внутри deadzone
            s.axes[(int)GamepadAxis::LeftTrigger]  = 0.35f;
            s.axes[(int)GamepadAxis::RightTrigger] = 0.9f;
            s.buttons = ButtonBit(GamepadButton::South) | ButtonBit(GamepadButton::DPadLeft) |
                        ButtonBit(GamepadButton::RightShoulder) | ButtonBit(GamepadButton::Start);
            s.touches[0] = { true, 3, { 0.3f, 0.6f } };
            s.gyro  = { 0.2f, 0.6f, -0.3f };
            s.accel = { 0.1f, 0.95f, -0.2f };
        } else {
            s.axes[(int)GamepadAxis::LeftX] = axis(Key::A, Key::D);
            s.axes[(int)GamepadAxis::LeftY] = axis(Key::S, Key::W);
            s.axes[(int)GamepadAxis::LeftTrigger]  = float(IsKeyDown(Key::Z));
            s.axes[(int)GamepadAxis::RightTrigger] = float(IsKeyDown(Key::C));
            struct Map { Key key; GamepadButton b; };
            static constexpr Map kMap[] = {
                { Key::K, GamepadButton::South }, { Key::L, GamepadButton::East },
                { Key::J, GamepadButton::West },  { Key::I, GamepadButton::North },
                { Key::Q, GamepadButton::LeftShoulder }, { Key::E, GamepadButton::RightShoulder },
                { Key::Up, GamepadButton::DPadUp }, { Key::Down, GamepadButton::DPadDown },
                { Key::Left, GamepadButton::DPadLeft }, { Key::Right, GamepadButton::DPadRight },
                { Key::Enter, GamepadButton::Start }, { Key::Backspace, GamepadButton::Back },
                { Key::G, GamepadButton::Guide },
            };
            for (const auto& m : kMap)
                if (IsKeyDown(m.key)) s.buttons |= ButtonBit(m.b);
        }
        s.battery = { BatteryState::Discharging, 0.8f };
    }

    bool alive = true;

private:
    GamepadInfo m_Info;
    bool        m_Animate;
    float       m_Time = 0.0f;
};

// --- Раскладка схемы геймпада (мировые координаты от центра схемы) ---------
struct Spot {
    GamepadButton button;
    Vec2          pos;
    float         radius;
    Vec2          labelOffset;    // подпись относительно центра
    const char*   fixedLabel;     // nullptr - ButtonName модели
};

const Spot kSpots[] = {
    { GamepadButton::LeftShoulder,  { -5.5f, 4.3f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::RightShoulder, {  5.5f, 4.3f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::DPadUp,        { -5.5f, 2.35f }, 0.36f, { 0.0f, 0.0f }, "↑" },
    { GamepadButton::DPadDown,      { -5.5f, 0.85f }, 0.36f, { 0.0f, 0.0f }, "↓" },
    { GamepadButton::DPadLeft,      { -6.25f, 1.6f }, 0.36f, { 0.0f, 0.0f }, "←" },
    { GamepadButton::DPadRight,     { -4.75f, 1.6f }, 0.36f, { 0.0f, 0.0f }, "→" },
    { GamepadButton::North,         {  5.5f, 2.4f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::South,         {  5.5f, 0.8f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::West,          {  4.7f, 1.6f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::East,          {  6.3f, 1.6f }, 0.42f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::Back,          { -2.6f, 3.3f }, 0.28f, { 0.0f, 0.55f }, nullptr },
    { GamepadButton::Start,         {  2.6f, 3.3f }, 0.28f, { 0.0f, 0.55f }, nullptr },
    { GamepadButton::Guide,         {  0.0f, 1.25f }, 0.34f, { 0.0f, 0.0f }, nullptr },
    { GamepadButton::Misc1,         {  0.0f, 0.4f }, 0.24f, { 0.75f, 0.0f }, nullptr },
    { GamepadButton::LeftStick,     { -2.6f, -1.0f }, 1.25f, { 0.0f, -1.6f }, nullptr },
    { GamepadButton::RightStick,    {  2.6f, -1.0f }, 1.25f, { 0.0f, -1.6f }, nullptr },
    { GamepadButton::LeftPaddle1,   { -5.5f, -1.3f }, 0.24f, { -1.1f, 0.0f }, nullptr },
    { GamepadButton::RightPaddle1,  {  5.5f, -1.3f }, 0.24f, {  1.1f, 0.0f }, nullptr },
    { GamepadButton::LeftPaddle2,   { -5.5f, -2.1f }, 0.24f, { -1.1f, 0.0f }, nullptr },
    { GamepadButton::RightPaddle2,  {  5.5f, -2.1f }, 0.24f, {  1.1f, 0.0f }, nullptr },
    { GamepadButton::LeftFn,        { -5.5f, -2.9f }, 0.24f, { -1.1f, 0.0f }, nullptr },
    { GamepadButton::RightFn,       {  5.5f, -2.9f }, 0.24f, {  1.1f, 0.0f }, nullptr },
};

constexpr Vec2  kPadOrigin   = { -3.6f, -0.5f };
constexpr Rect  kTouchpad    = { -1.9f, 2.2f, 3.8f, 2.2f };        // от центра схемы
constexpr float kTriggerY    = 5.3f;

const Color kIdle    = Color::Hex(0x5C6680FF);
const Color kDown    = Color::Hex(0x4CAF50FF);
const Color kFlash   = Color::Hex(0xFFEB3BFF);
const Color kText    = Color::Hex(0xE3E7F1FF);
const Color kDim     = Color::Hex(0x8A93A8FF);
const Color kAccent  = Color::Hex(0xFFB74DFF);

struct LightPreset { const char* name; Color color; };
const LightPreset kLights[] = {
    { "red", Color::Hex(0xFF2020FF) }, { "green", Color::Hex(0x20FF40FF) }, { "blue", Color::Hex(0x2040FFFF) },
    { "purple", Color::Hex(0xA020FFFF) }, { "white", Color::White() }, { "off", Color::Black() },
};

struct TriggerPreset { const char* name; TriggerEffect left, right; };
const TriggerPreset kTriggerPresets[] = {
    { "Off",                            TriggerEffect::Off(),                  TriggerEffect::Off() },
    { "Feedback (L soft, R hard)",      TriggerEffect::Feedback(2, 4),         TriggerEffect::Feedback(4, 8) },
    { "Weapon (trigger pull + click)",  TriggerEffect::Weapon(2, 5, 6),        TriggerEffect::Weapon(3, 6, 8) },
    { "Vibration (L 20 Hz, R 40 Hz)",   TriggerEffect::Vibration(1, 5, 20),    TriggerEffect::Vibration(1, 8, 40) },
};

const char* MicName(MicLed m) {
    switch (m) { case MicLed::Off: return "off"; case MicLed::On: return "on"; case MicLed::Pulse: return "pulse"; }
    return "?";
}

std::string BatteryText(const GamepadBattery& b) {
    const char* st = "unknown";
    switch (b.state) {
        case BatteryState::Unknown:     st = "unknown"; break;
        case BatteryState::Wired:       st = "wired"; break;
        case BatteryState::Discharging: st = "discharging"; break;
        case BatteryState::Charging:    st = "charging"; break;
        case BatteryState::Full:        st = "full"; break;
    }
    if (b.level < 0.0f) return st;
    return Format("%d%% %s", int(std::lround(b.level * 100.0f)), st);
}

std::string FeatureText(const GamepadInfo& info) {
    struct F { GamepadFeature f; const char* name; };
    static constexpr F kNames[] = {
        { GamepadFeature::Rumble, "rumble" }, { GamepadFeature::Light, "light" },
        { GamepadFeature::PlayerLeds, "player LEDs" }, { GamepadFeature::Gyro, "gyro" },
        { GamepadFeature::Accelerometer, "accel" }, { GamepadFeature::Touchpad, "touchpad" },
        { GamepadFeature::Battery, "battery" }, { GamepadFeature::AdaptiveTriggers, "adaptive triggers" },
        { GamepadFeature::MicLed, "mic LED" },
    };
    std::string s;
    for (const auto& f : kNames)
        if (info.Has(f.f)) s += (s.empty() ? "" : ", ") + std::string(f.name);
    return s.empty() ? "buttons + axes only" : s;
}

void FilledCircle(Vec2 c, float r, Color color) {
    Debug::DrawCircle(c, r * 0.5f, color, r, 24);
}

// Нажатая кнопка - толстое кольцо: Debug:: рисуется поверх текста, а подпись
// внутри должна оставаться видна.
void PressedCircle(Vec2 c, float r, Color color) {
    Debug::DrawCircle(c, r * 0.8f, color, r * 0.4f, 24);
}

// ===========================================================================

class InputView : public GameObject {
public:
    InputView(std::shared_ptr<Graphics::Font> ui, std::shared_ptr<Graphics::Font> mono, std::string shotPath)
        : m_Ui(std::move(ui)), m_Mono(std::move(mono)), m_ShotPath(std::move(shotPath)) {}

    void OnInit() override {
        m_Slots   = MakeText({ -17.3f, 9.6f }, 0.42f, TextAlign::Left, VertAlign::Top, kText);
        m_Info    = MakeText({ 5.4f, 5.6f }, 0.36f, TextAlign::Left, VertAlign::Top, kText);
        m_Output  = MakeText({ 12.0f, 5.6f }, 0.36f, TextAlign::Left, VertAlign::Top, kText);
        m_Motion  = MakeText({ 5.4f, -2.2f }, 0.32f, TextAlign::Left, VertAlign::Top, kDim, true);
        m_Raw     = MakeText({ -17.3f, -5.3f }, 0.34f, TextAlign::Left, VertAlign::Top, kDim, true);
        m_Help    = MakeText({ 5.4f, -5.3f }, 0.32f, TextAlign::Left, VertAlign::Top, kDim);
        m_Events  = MakeText({ -17.3f, 5.6f }, 0.32f, TextAlign::Left, VertAlign::Top, kDim);
        m_Status  = MakeText({ kPadOrigin.x, kPadOrigin.y - 4.0f }, 0.36f, TextAlign::Center, VertAlign::Middle, kAccent);
        for (const Spot& s : kSpots) {
            const bool inside = s.labelOffset.x == 0.0f && s.labelOffset.y == 0.0f;
            const float size = inside ? std::min(s.radius * 0.95f, 0.36f) : 0.3f;
            m_Labels.push_back(MakeText(kPadOrigin + s.pos + s.labelOffset, size,
                                        TextAlign::Center, VertAlign::Middle, kText));
        }
        m_TriggerLabels[0] = MakeText(kPadOrigin + Vec2{ -5.5f, kTriggerY + 0.6f }, 0.32f, TextAlign::Center, VertAlign::Middle, kText);
        m_TriggerLabels[1] = MakeText(kPadOrigin + Vec2{  5.5f, kTriggerY + 0.6f }, 0.32f, TextAlign::Center, VertAlign::Middle, kText);
        m_TouchLabel = MakeText(kPadOrigin + Vec2{ kTouchpad.x + kTouchpad.width * 0.5f, kTouchpad.y + kTouchpad.height - 0.3f },
                                0.26f, TextAlign::Center, VertAlign::Middle, kDim);

        m_Help->text =
            "1 lightbar  2 player LEDs  3 mic LED\n"
            "4 heavy motor  5 light motor  8 rumble = triggers\n"
            "6 adaptive triggers  7 reset gyro  Tab next pad\n"
            "R record raw reports  V keyboard gamepad  P screenshot";

        m_Listener = AddGamepadConnectionListener([this](Gamepad& pad, bool connected) {
            m_Log.push_back(Format("%s slot %d: %s", connected ? "+" : "-", pad.Slot(), pad.Name().c_str()));
            if (m_Log.size() > 5) m_Log.pop_front();
        });

    }

    void OnDestroy() override {
        RemoveGamepadConnectionListener(m_Listener);
        if (m_Virtual) m_Virtual->alive = false;
    }

    void OnUpdate(float dt) override {
        m_Time += dt;
        HandleKeys();
        Gamepad* pad = Selected();
        UpdateSlots(pad);
        for (float& f : m_Flash) f = std::max(0.0f, f - dt);
        if (pad->IsConnected()) {
            for (int i = 0; i < (int)GamepadButton::Count; ++i)
                if (pad->IsPressed((GamepadButton)i)) m_Flash[i] = 0.2f;
            m_Angles = m_Angles + pad->GyroDelta();
            if (m_TriggerRumble) pad->SetRumble(pad->LeftTrigger(), pad->RightTrigger());
            if (m_Recording) RecordRaw(*pad);
        }
        DrawPad(*pad);
        UpdatePanels(*pad);

        // Режим скриншота: настоящему геймпаду - время на подключение (HID
        // инициализируется в своём потоке); нет его - анимированный виртуальный.
        if (!m_ShotPath.empty()) {
            ++m_Frames;
            if (m_Frames == 60 && GamepadCount() == 0) {
                m_Virtual = std::make_shared<KeyboardPad>(true);
                ConnectVirtualGamepad(m_Virtual);
            }
            if (m_Frames == 120) TakeShot(m_ShotPath, true);
        }
    }

private:
    TextRenderer* MakeText(Vec2 pos, float size, TextAlign h, VertAlign v, Color color, bool mono = false) {
        auto* go = GetScene()->Instantiate<GameObject>();
        go->transform.SetPosition(pos);
        auto* t = go->AddComponent<TextRenderer>();
        t->font     = mono && m_Mono ? m_Mono : m_Ui;
        t->fontSize = size;
        t->alignH   = h;
        t->alignV   = v;
        t->color    = color;
        return t;
    }

    Gamepad* Selected() {
        if (m_Selected >= 0 && GetGamepad(m_Selected)->IsConnected()) return GetGamepad(m_Selected);
        m_Selected = -1;
        return PrimaryGamepad();
    }

    void HandleKeys() {
        if (IsKeyPressed(Key::Tab)) {
            const int start = Selected()->Slot();
            for (int i = 1; i <= kMaxGamepads; ++i) {
                const int s = (start + i) % kMaxGamepads;
                if (GetGamepad(s)->IsConnected()) { m_Selected = s; break; }
            }
        }
        if (IsKeyPressed(Key::V)) {
            if (m_Virtual) { m_Virtual->alive = false; m_Virtual.reset(); }
            else { m_Virtual = std::make_shared<KeyboardPad>(false); ConnectVirtualGamepad(m_Virtual); }
        }
        if (IsKeyPressed(Key::P)) TakeShot(Platform::PersistentDataPath() + "/input_demo.png", false);

        Gamepad* pad = Selected();
        if (!pad->IsConnected()) return;
        if (IsKeyPressed(Key::Num1)) {
            m_Light = (m_Light + 1) % int(std::size(kLights));
            pad->SetLightColor(kLights[m_Light].color);
        }
        if (IsKeyPressed(Key::Num2)) {
            m_Player = m_Player >= 4 ? -1 : m_Player + 1;
            pad->SetPlayerIndex(m_Player);
        }
        if (IsKeyPressed(Key::Num3)) {
            if (auto* ds = pad->DualSense()) ds->SetMicLed(MicLed((int(ds->GetMicLed()) + 1) % 3));
        }
        if (IsKeyPressed(Key::Num4)) pad->SetRumble(1.0f, 0.0f, 0.5f);
        if (IsKeyPressed(Key::Num5)) pad->SetRumble(0.0f, 1.0f, 0.5f);
        if (IsKeyPressed(Key::Num6)) {
            m_TriggerPreset = (m_TriggerPreset + 1) % int(std::size(kTriggerPresets));
            if (auto* ds = pad->DualSense()) {
                ds->SetLeftTriggerEffect(kTriggerPresets[m_TriggerPreset].left);
                ds->SetRightTriggerEffect(kTriggerPresets[m_TriggerPreset].right);
            }
        }
        if (IsKeyPressed(Key::Num7)) m_Angles = { 0, 0, 0 };
        if (IsKeyPressed(Key::Num8)) {
            m_TriggerRumble = !m_TriggerRumble;
            if (!m_TriggerRumble) pad->StopRumble();
        }
        if (IsKeyPressed(Key::R)) {
            m_Recording = !m_Recording;
            if (m_Recording) {
                m_RecordPath = Platform::PersistentDataPath() + "/gamepad_raw.log";
                m_RecordFile.open(m_RecordPath, std::ios::app);
                m_RecordFile << "# " << pad->Name() << " (" << GamepadDb::ConnectionName(pad->Info().connection) << ")\n";
                FIRE2D_INFO("recording raw reports -> " + m_RecordPath);
            } else {
                m_RecordFile.close();
            }
        }
    }

    void RecordRaw(Gamepad& pad) {
        std::vector<uint8_t> raw;
        if (!pad.LastRawReport(raw) || !m_RecordFile) return;
        m_RecordFile << Format("%9.3f", m_Time);
        for (uint8_t b : raw) m_RecordFile << Format(" %02x", b);
        m_RecordFile << '\n';
    }

    void UpdateSlots(Gamepad* selected) {
        std::string s = Format("Gamepads: %d connected   (Tab - select)\n", GamepadCount());
        for (int i = 0; i < kMaxGamepads; ++i) {
            Gamepad* p = GetGamepad(i);
            if (!p->IsConnected()) continue;
            const GamepadInfo& in = p->Info();
            s += Format("%s %d  %s  ·  %s / %s  ·  %s  ·  %s  ·  %04x:%04x  ·  %s\n",
                        p == selected ? "→" : "  ", i, in.name.c_str(),
                        GamepadDb::FamilyName(in.family), GamepadDb::ModelName(in.model),
                        GamepadDb::ConnectionName(in.connection), GamepadDb::BackendName(in.backend),
                        in.vendorId, in.productId, BatteryText(p->Battery()).c_str());
        }
        if (GamepadCount() == 0) s += "   connect a gamepad (USB or Bluetooth) - or press V for a keyboard gamepad\n";
        m_Slots->text = s;

        std::string ev = "Events:\n";
        for (const auto& e : m_Log) ev += e + "\n";
        m_Events->text = ev;
    }

    Vec2 P(Vec2 local) const { return kPadOrigin + local; }

    void DrawPad(Gamepad& pad) {
        const bool on = pad.IsConnected();
        for (size_t i = 0; i < std::size(kSpots); ++i) {
            const Spot& s = kSpots[i];
            const int b = (int)s.button;
            const bool stick = s.button == GamepadButton::LeftStick || s.button == GamepadButton::RightStick;
            const Vec2 c = P(s.pos);
            if (stick) {
                // Клик стиком - кольцо; сам стик - внутри.
                const Color ring = m_Flash[b] > 0 ? kFlash : pad.IsDown(s.button) ? kDown : kIdle;
                Debug::DrawCircle(c, s.radius, ring, pad.IsDown(s.button) ? 0.12f : 0.05f, 40);
                Debug::DrawCircle(c, s.radius * pad.stickDeadzoneMin, kIdle, 0.02f, 24);
                Debug::DrawCircle(c, s.radius * pad.stickDeadzoneMax, Color::Hex(0x3A4258FF), 0.02f, 40);
                const Vec2 raw = s.button == GamepadButton::LeftStick ? pad.RawLeftStick() : pad.RawRightStick();
                const Vec2 val = s.button == GamepadButton::LeftStick ? pad.LeftStick() : pad.RightStick();
                FilledCircle(c + raw * s.radius, 0.12f, kDim);
                FilledCircle(c + val * s.radius, 0.16f, kAccent);
                Debug::DrawLine(c, c + val * s.radius, kAccent, 0.04f);
            } else if (m_Flash[b] > 0.0f) {
                PressedCircle(c, s.radius, kFlash);
            } else if (pad.IsDown(s.button)) {
                PressedCircle(c, s.radius, kDown);
            } else {
                Debug::DrawCircle(c, s.radius, kIdle, 0.05f, 24);
            }
            const std::string label = s.fixedLabel ? s.fixedLabel
                : on ? pad.ButtonName(s.button)
                     : GamepadDb::ButtonName(GamepadFamily::Unknown, GamepadModel::Unknown, s.button);
            m_Labels[i]->text  = label;
            m_Labels[i]->color = on ? kText : kDim;
            // Подпись внутри кружка: длинные ("Triangle", "Options") - мельче.
            if (s.labelOffset.x == 0.0f && s.labelOffset.y == 0.0f && !stick) {
                const float base = std::min(s.radius * 0.95f, 0.36f);
                const float len  = float(label.size());
                m_Labels[i]->fontSize = len > 4.0f ? base * 4.5f / len : base;
            }
        }

        // Триггеры: полоса значения + отметка точки нажатия.
        for (int side = 0; side < 2; ++side) {
            const float v = side == 0 ? pad.LeftTrigger() : pad.RightTrigger();
            const GamepadButton tb = side == 0 ? GamepadButton::LeftTrigger : GamepadButton::RightTrigger;
            const Vec2 c = P({ side == 0 ? -5.5f : 5.5f, kTriggerY });
            const float w = 2.6f, h = 0.42f;
            Debug::DrawBox({ c.x - w * 0.5f, c.y - h * 0.5f, w, h }, kIdle, 0.04f);
            if (v > 0.0f) {
                const float fw = w * v;
                Debug::DrawLine({ c.x - w * 0.5f, c.y }, { c.x - w * 0.5f + fw, c.y },
                                m_Flash[(int)tb] > 0 ? kFlash : pad.IsDown(tb) ? kDown : kAccent, h - 0.08f);
            }
            const float px = c.x - w * 0.5f + w * pad.triggerPressPoint;
            Debug::DrawLine({ px, c.y - h * 0.6f }, { px, c.y + h * 0.6f }, kText, 0.03f);
            m_TriggerLabels[side]->text = Format("%s  %.2f", pad.ButtonName(tb), v);
        }

        // Тачпад: рамка (клик - заливка рамки) + касания.
        const Rect tp = { kPadOrigin.x + kTouchpad.x, kPadOrigin.y + kTouchpad.y, kTouchpad.width, kTouchpad.height };
        const bool tpDown = pad.IsDown(GamepadButton::Touchpad);
        Debug::DrawBox(tp, m_Flash[(int)GamepadButton::Touchpad] > 0 ? kFlash : tpDown ? kDown : kIdle, tpDown ? 0.1f : 0.04f);
        for (int i = 0; i < kMaxGamepadTouches; ++i) {
            const GamepadTouch& t = pad.Touch(i);
            if (!t.down) continue;
            const Vec2 p = { tp.x + t.position.x * tp.width, tp.y + tp.height - t.position.y * tp.height };
            FilledCircle(p, 0.16f, i == 0 ? Color::Hex(0x4FC3F7FF) : Color::Hex(0xF06292FF));
        }
        m_TouchLabel->text = on && pad.Has(GamepadFeature::Touchpad) ? "touchpad" : "";

        // Движение: ориентация (интеграл гироскопа) и вектор ускорения.
        const Vec2 oc = { 6.8f, 0.3f }, ac = { 10.4f, 0.3f };
        const float r = 1.2f;
        Debug::DrawCircle(oc, r, kIdle, 0.04f, 40);
        Debug::DrawCircle(ac, r, kIdle, 0.04f, 40);
        if (on && pad.Has(GamepadFeature::Gyro)) {
            const float roll = m_Angles.z, yaw = m_Angles.y;
            const float lift = std::sin(std::clamp(m_Angles.x, -1.5f, 1.5f)) * r * 0.8f;
            const Vec2 dir = { std::cos(roll), std::sin(roll) };
            const Vec2 mid = oc + Vec2{ -dir.y, dir.x } * lift;
            Debug::DrawLine(mid - dir * r * 0.9f, mid + dir * r * 0.9f, Color::Hex(0x4FC3F7FF), 0.06f);
            Debug::DrawArrow(oc, oc + Vec2{ -std::sin(yaw), std::cos(yaw) } * r * 0.8f, kAccent, 0.05f);
        }
        if (on && pad.Has(GamepadFeature::Accelerometer)) {
            const Vec3 a = pad.Accelerometer();
            Debug::DrawArrow(ac, ac + Vec2{ a.x, a.y } * r, Color::Hex(0x81C784FF), 0.05f);
        }
    }

    void UpdatePanels(Gamepad& pad) {
        if (!pad.IsConnected()) {
            m_Info->text = "No gamepad selected";
            m_Output->text = "";
            m_Motion->text = "";
            m_Raw->text = "";
            m_Status->text = "";
            return;
        }
        const GamepadInfo& in = pad.Info();
        const GamepadDeviceStats st = pad.Stats();
        m_Info->text = Format(
            "%s\nFamily: %s   Model: %s\nConnection: %s   Backend: %s\nVID:PID %04x:%04x   Slot %d\n"
            "Battery: %s\nReports: %.0f Hz   bad: %u   out: %u (errors %u)\nConfirm: %s   Cancel: %s",
            in.name.c_str(), GamepadDb::FamilyName(in.family), GamepadDb::ModelName(in.model),
            GamepadDb::ConnectionName(in.connection), GamepadDb::BackendName(in.backend),
            in.vendorId, in.productId, pad.Slot(), BatteryText(pad.Battery()).c_str(),
            st.reportsPerSecond, st.badReports, st.outputReports, st.outputErrors, pad.ButtonName(pad.ConfirmButton()),
            pad.ButtonName(pad.CancelButton()));
        m_Info->text += "\n" + FeatureText(in);

        std::string out = "Output\n";
        out += Format("Rumble  low %.2f  high %.2f%s\n", pad.RumbleLow(), pad.RumbleHigh(),
                      m_TriggerRumble ? "  (triggers)" : "");
        out += Format("Lightbar  %s\n", pad.Has(GamepadFeature::Light) ? (m_Light < 0 ? "player color" : kLights[m_Light].name) : "-");
        out += Format("Player LEDs  %s\n", pad.Has(GamepadFeature::PlayerLeds) ? (m_Player < 0 ? "off / slot" : Format("player %d", m_Player + 1).c_str()) : "-");
        if (auto* ds = pad.DualSense()) {
            out += Format("Mic LED  %s\n", MicName(ds->GetMicLed()));
            out += Format("Triggers  %s\n", kTriggerPresets[m_TriggerPreset].name);
        } else {
            out += "Mic LED  -\nTriggers  -\n";
        }
        out += m_Recording ? "REC raw reports -> gamepad_raw.log" : "";
        m_Output->text = out;

        const Vec3 g = pad.Gyro(), a = pad.Accelerometer();
        m_Motion->text = Format("gyro  %+6.2f %+6.2f %+6.2f rad/s\naccel %+6.2f %+6.2f %+6.2f g\n"
                                "angle %+6.1f %+6.1f %+6.1f deg (7 - reset)",
                                g.x, g.y, g.z, a.x, a.y, a.z,
                                m_Angles.x * Rad2Deg, m_Angles.y * Rad2Deg, m_Angles.z * Rad2Deg);

        std::vector<uint8_t> raw;
        if (pad.LastRawReport(raw)) {
            std::string hex = Format("Raw input report (%zu bytes)\n", raw.size());
            for (size_t i = 0; i < raw.size(); ++i) {
                if (i % 16 == 0) hex += Format("%02zx: ", i);
                hex += Format("%02x%s", raw[i], (i % 16 == 15 || i + 1 == raw.size()) ? "\n" : " ");
            }
            m_Raw->text = hex;
        } else {
            m_Raw->text = "Raw report: only for gamepads on Fire2D's own HID drivers (DualSense)";
        }
        const GamepadButton any = pad.AnyPressed();
        if (any != GamepadButton::Count) m_LastPressed = Format("last pressed: %s  (%s)", pad.ButtonName(any), GamepadDb::ButtonId(any));
        m_Status->text = m_LastPressed;
    }

    void TakeShot(const std::string& path, bool quit) {
        Application* app = GetScene()->GetApplication();
        app->CaptureBackbuffer([path, quit, app](const Graphics::PixelReadback& r) {
            if (r.ok) {
                const auto png = IO::EncodePng(r.pixels.data(), r.width, r.height, 4);
                std::ofstream f(path, std::ios::binary);
                f.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
                FIRE2D_INFO("screenshot -> " + path);
            }
            if (quit) app->Quit();
        });
    }

    std::shared_ptr<Graphics::Font> m_Ui, m_Mono;
    std::string m_ShotPath;
    int m_Frames = 0;
    float m_Time = 0.0f;

    TextRenderer *m_Slots = nullptr, *m_Info = nullptr, *m_Output = nullptr, *m_Motion = nullptr,
                 *m_Raw = nullptr, *m_Help = nullptr, *m_Events = nullptr, *m_Status = nullptr,
                 *m_TouchLabel = nullptr;
    std::array<TextRenderer*, 2> m_TriggerLabels{};
    std::vector<TextRenderer*> m_Labels;
    std::array<float, (int)GamepadButton::Count> m_Flash{};
    std::deque<std::string> m_Log;
    std::string m_LastPressed;
    int m_Listener = 0;

    int m_Selected = -1;
    int m_Light = -1, m_Player = -1, m_TriggerPreset = 0;
    bool m_TriggerRumble = false;
    Vec3 m_Angles{ 0, 0, 0 };
    bool m_Recording = false;
    std::string m_RecordPath;
    std::ofstream m_RecordFile;
    std::shared_ptr<KeyboardPad> m_Virtual;
};

class InputScene : public Scene {
public:
    explicit InputScene(std::string shot) : m_Shot(std::move(shot)) {}

    void OnLoad() override {
        auto* cam = Camera::CreateOrthographic(*this, 20.0f);
        cam->backgroundColor = Color::Hex(0x161B29FF);
        auto ui   = Assets::LoadFont("fres://Fonts/Ui");
        auto mono = Assets::LoadFont("fres://Fonts/Mono");
        if (!ui) ui = mono;
        if (!ui) FIRE2D_WARN("InputDemo: fonts missing (Windows-only TTF) - text is hidden");
        Instantiate<InputView>(ui, mono, m_Shot);
    }
    void OnUnload() override {}

private:
    std::string m_Shot;
};

class InputDemo : public Application {
public:
    InputDemo() : Application(WindowDesc{ "Fire2D - InputDemo (gamepads)", 1600, 900 }) {}

    void OnInit() override {
        Assets::MountFres("InputDemo.fres");
        const char* shot = std::getenv("FIRE2D_INPUTDEMO_SHOT");
        LoadScene(std::make_unique<InputScene>(shot ? shot : ""));
    }
};

} // namespace

int main(int, char**) {
    InputDemo demo;
    demo.Run();
    return 0;
}
