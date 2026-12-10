// Система действий: контролы (текст / имена / иконки), действия на клавиатуре
// и виртуальных геймпадах (защёлки, составные привязки, наибольшая величина,
// схема управления, фильтр устройств), сохранение переназначений,
// переназначение, навигация UI (Selectable::FindSelectable, EventSystem).
// Headless: клавиши - detail::OnKey, геймпады - ConnectVirtualGamepad.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Input/GamepadDb.h>
#include <Fire2D/Input/Input.h>
#include <Fire2D/Input/InputActionMap.h>
#include <Fire2D/Input/InputPrompts.h>
#include <Fire2D/Input/InputRebind.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/UI/Button.h>
#include <Fire2D/UI/Canvas.h>
#include <Fire2D/UI/EventSystem.h>
#include <Fire2D/UI/RectTransform.h>
#include <Fire2D/UI/Slider.h>
#include <Fire2D/UI/Text.h>
#include <Fire2D/UI/TextInput.h>
#include <Fire2D/UI/Toggle.h>

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Input;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Кадр: защёлки прошлого кадра сброшены -> события -> геймпады -> действия.
void Frame(const std::function<void()>& inject = {}, float dt = kDt) {
    Input::detail::BeginFrame();
    if (inject) inject();
    Input::detail::UpdateGamepads(dt);
    Input::detail::UpdateActions(dt);
}

void KeyEvent(Key key, bool down) { Input::detail::OnKey(key, down); }

class FakePad final : public IGamepadDevice {
public:
    explicit FakePad(GamepadModel model, std::string id) : m_Id(std::move(id)) {
        m_Info.backend = GamepadBackend::Virtual;
        m_Info.connection = GamepadConnection::Virtual;
        m_Info.model = model;
        m_Info.family = GamepadDb::FamilyOf(model);
        m_Info.features = GamepadDb::FeaturesOf(model);
        m_Info.name = "Fake";
    }
    const GamepadInfo& Info() const override { return m_Info; }
    std::string Identity() const override { return m_Id; }
    bool IsAlive() const override { return alive; }
    void Snapshot(GamepadFrame& out) override { out.state = state; }

    void Press(GamepadButton b)   { state.buttons |= ButtonBit(b); }
    void Release(GamepadButton b) { state.buttons &= ~ButtonBit(b); }

    GamepadState state;
    bool alive = true;
private:
    GamepadInfo m_Info;
    std::string m_Id;
};

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// ===========================================================================

void TestControls() {
    std::optional<Test::Suite> suite;
    suite.emplace("Actions: InputControl text");
    const InputControl samples[] = {
        Key::Space, Key::Num1, Key::GraveAccent, MouseButton::Left, MouseControl::Scroll,
        GamepadButton::South, GamepadButton::RightPaddle2, GamepadAxis::LeftTrigger,
        GamepadControl::LeftStick, GamepadControl::Confirm,
    };
    bool roundTrip = true;
    for (const InputControl& c : samples) {
        InputControl back;
        roundTrip &= InputControl::Parse(c.ToString(), back) && back == c;
    }
    CHECK(roundTrip);
    bool allKeys = true;
    for (int k = 0; k < int(Key::Count); ++k) {
        InputControl back;
        allKeys &= InputControl::Parse(InputControl(Key(k)).ToString(), back) && back == InputControl(Key(k));
    }
    CHECK(allKeys);
    bool allButtons = true;
    for (int b = 0; b < int(GamepadButton::Count); ++b) {
        InputControl back;
        allButtons &= InputControl::Parse(InputControl(GamepadButton(b)).ToString(), back) &&
                      back == InputControl(GamepadButton(b));
    }
    CHECK(allButtons);
    CHECK(InputControl(Key::Space).ToString() == "Keyboard/Space");
    CHECK(InputControl(GamepadControl::DPad).ToString() == "Gamepad/DPad");
    CHECK(InputControl(GamepadControl::LeftStick).ToString() == "Gamepad/LeftStick");
    CHECK(InputControl(GamepadButton::LeftStick).ToString() == "Gamepad/LeftStickPress");
    InputControl c;
    CHECK(InputControl::Parse("Gamepad/LeftTrigger", c) && c == InputControl(GamepadButton::LeftTrigger));
    CHECK(InputControl::Parse("GamepadAxis/LeftTrigger", c) && c == InputControl(GamepadAxis::LeftTrigger));
    CHECK(!InputControl::Parse("Keyboard/Nope", c));
    CHECK(!InputControl::Parse("Joystick/A", c));
    CHECK(!InputControl::Parse("Space", c));
    CHECK(!InputControl(Key::Unknown).IsValid());
    CHECK(InputControl(MouseButton::Right).Device() == InputDeviceKind::Mouse);
    CHECK(InputControl(GamepadAxis::LeftX).Device() == InputDeviceKind::Gamepad);
    CHECK(InputControl(GamepadControl::Cancel).IsButton() && !InputControl(GamepadControl::LeftStick).IsButton());

    suite.emplace("Actions: prompts / icons");
    CHECK(std::string(KeyName(Key::Space)) == "Space");
    CHECK(std::string(KeyName(Key::LShift)) == "Left Shift");
    CHECK(ControlDisplayName(GamepadControl::Confirm, GamepadFamily::PlayStation) == "Cross");
    CHECK(ControlDisplayName(GamepadControl::Confirm, GamepadFamily::Nintendo) == "A");
    CHECK(ControlDisplayName(GamepadControl::Cancel, GamepadFamily::Nintendo) == "B");
    CHECK(ControlDisplayName(GamepadControl::Confirm, GamepadFamily::Xbox) == "A");
    CHECK(ControlDisplayName(GamepadAxis::RightTrigger, GamepadFamily::PlayStation) == "R2");
    CHECK(ControlDisplayName(MouseButton::Left) == "Left Mouse");
    CHECK(ControlIconId(Key::Space) == "keyboard/space");
    CHECK(ControlIconId(GamepadButton::South, GamepadFamily::PlayStation) == "playstation/cross");
    CHECK(ControlIconId(GamepadControl::Confirm, GamepadFamily::Nintendo) == "nintendo/a");
    CHECK(ControlIconId(GamepadButton::Back, GamepadFamily::Nintendo) == "nintendo/minus");
    CHECK(ControlIconId(GamepadButton::DPadUp, GamepadFamily::Xbox) == "xbox/dpad_up");
    CHECK(ControlIconId(GamepadButton::Back, GamepadFamily::PlayStation, GamepadModel::DualSense) == "playstation/create");
    CHECK(ControlIconId(GamepadControl::LeftStick, GamepadFamily::PlayStation) == "playstation/left_stick");
    CHECK(ControlIconId(GamepadAxis::RightTrigger, GamepadFamily::PlayStation) == "playstation/r2");
    CHECK(ControlIconId(GamepadButton::North, GamepadFamily::Unknown) == "xbox/y");
    CHECK(ControlIconId(MouseButton::Left) == "mouse/left");
}

void TestKeyboardActions() {
    std::optional<Test::Suite> suite;
    suite.emplace("Actions: keyboard button");
    InputActionMap map("Test");
    InputAction& jump = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& move = map.AddVector2("Move").BindVector(Key::W, Key::S, Key::A, Key::D);
    InputAction& turn = map.AddAxis("Turn").BindAxis(Key::Q, Key::E);
    CHECK(map.Find("Jump") == &jump && map.Find("Nope") == nullptr);

    Frame();
    CHECK(!jump.IsDown() && !jump.IsPressed());
    Frame([] { KeyEvent(Key::Space, true); });
    CHECK(jump.IsDown() && jump.IsPressed() && !jump.IsReleased());
    CHECK(Near(jump.Value(), 1.0f));
    CHECK(map.CurrentScheme() == InputScheme::KeyboardMouse);
    Frame();
    CHECK(jump.IsDown() && !jump.IsPressed());
    CHECK(Near(jump.HeldTime(), kDt));
    Frame([] { KeyEvent(Key::Space, false); });
    CHECK(!jump.IsDown() && jump.IsReleased() && jump.HeldTime() == 0.0f);

    // Нажали и отпустили между кадрами.
    Frame([] { KeyEvent(Key::Space, true); KeyEvent(Key::Space, false); });
    CHECK(jump.IsPressed() && jump.IsReleased() && !jump.IsDown());
    Frame();
    CHECK(!jump.IsPressed() && !jump.IsReleased());

    suite.emplace("Actions: composites");
    Frame([] { KeyEvent(Key::W, true); KeyEvent(Key::D, true); });
    CHECK(Near(move.Vector().x, 0.7071f) && Near(move.Vector().y, 0.7071f));
    CHECK(Near(move.Value(), 1.0f) && move.IsDown());
    Frame([] { KeyEvent(Key::W, false); KeyEvent(Key::D, false); KeyEvent(Key::A, true); });
    CHECK(Near(move.Vector().x, -1.0f) && Near(move.Vector().y, 0.0f));
    Frame([] { KeyEvent(Key::A, false); KeyEvent(Key::E, true); });
    CHECK(Near(turn.Value(), 1.0f) && move.Vector().x == 0.0f);
    Frame([] { KeyEvent(Key::Q, true); });
    CHECK(Near(turn.Value(), 0.0f));
    Frame([] { KeyEvent(Key::E, false); });
    CHECK(Near(turn.Value(), -1.0f));
    Frame([] { KeyEvent(Key::Q, false); });

    CHECK(jump.DisplayName() == "Space");
    CHECK(move.DisplayName() == "W/A/S/D");
    CHECK(turn.DisplayName(InputScheme::KeyboardMouse, nullptr) == "Q/E");
    CHECK(jump.DisplayName(InputScheme::Gamepad, nullptr) == "A");      // без геймпада - подписи Xbox
    CHECK(move.DisplayName(InputScheme::Gamepad, nullptr).empty());     // геймпадной привязки нет

    suite.emplace("Actions: enable / disable");
    Frame([] { KeyEvent(Key::Space, true); });
    CHECK(jump.IsPressed());
    map.Disable();
    CHECK(!jump.IsDown() && !map.IsEnabled());
    Frame();
    CHECK(!jump.IsDown());
    map.Enable();
    Frame();
    CHECK(jump.IsDown() && !jump.IsPressed());      // зажата до включения - не "нажатие"
    Frame([] { KeyEvent(Key::Space, false); });
    CHECK(jump.IsReleased());

    map.useKeyboardMouse = false;
    Frame([] { KeyEvent(Key::Space, true); });
    CHECK(!jump.IsDown());
    CHECK(map.CurrentScheme() == InputScheme::KeyboardMouse);   // последний ввод был клавиатурный
    Frame([] { KeyEvent(Key::Space, false); });
}

void TestGamepadActions() {
    std::optional<Test::Suite> suite;
    suite.emplace("Actions: gamepad");
    InputActionMap map("Pad");
    InputAction& jump = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& move = map.AddVector2("Move").BindVector(Key::W, Key::S, Key::A, Key::D)
                           .Bind(GamepadControl::LeftStick);
    InputAction& gas  = map.AddAxis("Gas").Bind(GamepadAxis::RightTrigger);
    InputAction& ok   = map.AddButton("Ok").Bind(GamepadControl::Confirm);
    InputAction& down = map.AddButton("Down").Bind(GamepadAxis::LeftY, -1.0f);   // стик вниз
    InputAction& lean = map.AddAxis("Lean").Bind(GamepadAxis::LeftY);

    auto ds = std::make_shared<FakePad>(GamepadModel::DualSense, "act-ds");
    Gamepad* pad = ConnectVirtualGamepad(ds);
    CHECK(pad != nullptr);
    Frame();

    // Кнопка геймпада, пока клавиша уже держит действие, - не новое нажатие.
    Frame([] { KeyEvent(Key::Space, true); });
    CHECK(jump.IsPressed());
    ds->Press(GamepadButton::South);
    Frame();
    CHECK(jump.IsDown() && !jump.IsPressed());
    Frame([] { KeyEvent(Key::Space, false); });
    CHECK(jump.IsDown());                             // держит кнопка геймпада
    ds->Release(GamepadButton::South);
    Frame();
    CHECK(jump.IsReleased());

    ds->Press(GamepadButton::South);
    Frame();
    CHECK(jump.IsPressed());
    CHECK(map.CurrentScheme() == InputScheme::Gamepad && map.CurrentGamepad() == pad);
    CHECK(jump.LastScheme() == InputScheme::Gamepad && jump.LastGamepad() == pad);
    CHECK(jump.DisplayName() == "Cross");
    ds->Release(GamepadButton::South);

    // Стик: deadzone геймпада применён; наибольшая величина из привязок.
    ds->state.axes[int(GamepadAxis::LeftX)] = 0.1f;
    Frame();
    CHECK(move.Vector().x == 0.0f && !move.IsDown());
    ds->state.axes[int(GamepadAxis::LeftX)] = 0.95f;
    Frame();
    CHECK(Near(move.Vector().x, 1.0f) && move.IsDown());
    ds->state.axes[int(GamepadAxis::LeftX)] = 0.4f;   // (0.4-0.125)/0.8 = 0.34
    Frame([] { KeyEvent(Key::A, true); });
    CHECK(Near(move.Vector().x, -1.0f));               // клавиша (1.0) сильнее стика (0.34)
    Frame([] { KeyEvent(Key::A, false); });
    CHECK(Near(move.Vector().x, 0.34375f));
    ds->state.axes[int(GamepadAxis::LeftX)] = 0.0f;

    ds->state.axes[int(GamepadAxis::RightTrigger)] = 0.7f;
    Frame();
    CHECK(Near(gas.Value(), 0.7f) && gas.IsDown() && gas.IsPressed());
    ds->state.axes[int(GamepadAxis::RightTrigger)] = 0.3f;
    Frame();
    CHECK(Near(gas.Value(), 0.3f) && !gas.IsDown() && gas.IsReleased());
    ds->state.axes[int(GamepadAxis::RightTrigger)] = 0.0f;

    // Ось в КНОПКЕ - направленная: знак привязки выбирает сторону стика, другая
    // сторона - не нажатие. Осевое действие на той же оси - в обе стороны.
    ds->state.axes[int(GamepadAxis::LeftY)] = 1.0f;          // стик вверх
    Frame();
    CHECK(!down.IsDown() && !down.IsPressed() && down.Value() == 0.0f);
    CHECK(lean.IsDown() && Near(lean.Value(), 1.0f));
    ds->state.axes[int(GamepadAxis::LeftY)] = -1.0f;         // стик вниз
    Frame();
    CHECK(down.IsDown() && down.IsPressed() && Near(down.Value(), 1.0f));
    CHECK(lean.IsDown() && Near(lean.Value(), -1.0f));
    ds->state.axes[int(GamepadAxis::LeftY)] = 0.0f;
    Frame();
    CHECK(down.IsReleased() && !lean.IsDown());

    suite.emplace("Actions: confirm / slots / schemes");
    ds->Press(GamepadButton::South);
    Frame();
    CHECK(ok.IsPressed());                              // PlayStation: Confirm = South (Cross)
    ds->Release(GamepadButton::South);
    Frame();

    auto sw = std::make_shared<FakePad>(GamepadModel::SwitchPro, "act-sw");
    Gamepad* pad2 = ConnectVirtualGamepad(sw);
    CHECK(pad2 != nullptr && pad2 != pad);
    sw->Press(GamepadButton::South);
    Frame();
    CHECK(!ok.IsPressed());                             // Nintendo: Confirm = East
    sw->Release(GamepadButton::South);
    sw->Press(GamepadButton::East);
    Frame();
    CHECK(ok.IsPressed() && map.CurrentGamepad() == pad2);
    CHECK(ok.DisplayName() == "A");
    sw->Release(GamepadButton::East);
    Frame();

    // Набор только второго геймпада не видит первый.
    map.gamepadSlot = pad2->Slot();
    ds->Press(GamepadButton::South);
    Frame();
    CHECK(!jump.IsDown());
    sw->Press(GamepadButton::South);
    Frame();
    CHECK(jump.IsPressed());
    ds->Release(GamepadButton::South);
    sw->Release(GamepadButton::South);
    map.gamepadSlot = kNoGamepad;
    ds->Press(GamepadButton::South);
    Frame();
    CHECK(!jump.IsDown() && map.CurrentGamepad() == nullptr);
    ds->Release(GamepadButton::South);
    map.gamepadSlot = kAnyGamepad;

    // Геймпады отключены - схема для подсказок возвращается к клавиатуре.
    sw->Press(GamepadButton::East);
    Frame();
    CHECK(map.CurrentScheme() == InputScheme::Gamepad);
    ds->alive = sw->alive = false;
    Frame();
    CHECK(map.CurrentScheme() == InputScheme::KeyboardMouse);
}

void TestOverrides() {
    Test::Suite s("Actions: save / load overrides");
    InputActionMap map("Over");
    InputAction& jump = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& move = map.AddVector2("Move").BindVector(Key::W, Key::S, Key::A, Key::D);
    CHECK(map.SaveOverrides().empty());

    jump.Bindings()[0].parts[0] = Key::J;
    jump.Bindings()[1].parts[0] = GamepadButton::East;
    move.Bindings()[0].parts[2] = Key::Left;
    CHECK(jump.Bindings()[0].IsOverridden() && jump.Bindings()[0].defaults[0] == InputControl(Key::Space));
    const std::string saved = map.SaveOverrides();
    CHECK(saved.find("Jump/0=Keyboard/J\n") != std::string::npos);
    CHECK(saved.find("Jump/1=Gamepad/East\n") != std::string::npos);
    CHECK(saved.find("Move/0/left=Keyboard/Left\n") != std::string::npos);

    map.ResetOverrides();
    CHECK(jump.Bindings()[0].parts[0] == InputControl(Key::Space));
    CHECK(move.Bindings()[0].parts[2] == InputControl(Key::A));
    CHECK(map.SaveOverrides().empty());

    const std::string text = "# comment\n\n" + saved +
                             "Nope/0=Keyboard/K\nJump/9=Keyboard/K\nMove/0/sideways=Keyboard/K\n"
                             "Jump/0=Keyboard/NoSuchKey\nJump/0/up=Keyboard/K\ngarbage\n";
    CHECK(map.LoadOverrides(text) == 3);
    CHECK(jump.Bindings()[0].parts[0] == InputControl(Key::J));
    CHECK(jump.Bindings()[1].parts[0] == InputControl(GamepadButton::East));
    CHECK(move.Bindings()[0].parts[2] == InputControl(Key::Left));
    CHECK(map.SaveOverrides() == saved);

    // Переназначенная клавиша действительно работает.
    Frame([] { KeyEvent(Key::J, true); });
    CHECK(jump.IsPressed());
    Frame([] { KeyEvent(Key::J, false); });
}

void TestRebind() {
    std::optional<Test::Suite> suite;
    suite.emplace("Actions: rebind keyboard");
    InputActionMap map("Rebind");
    InputAction& jump = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& move = map.AddVector2("Move").BindVector(Key::W, Key::S, Key::A, Key::D)
                           .Bind(GamepadControl::LeftStick);

    InputControl got;
    int completed = 0, cancelled = 0;
    {
        InputRebind r(jump, jump.BindingIndex(InputScheme::KeyboardMouse));
        r.onComplete = [&](InputControl c) { got = c; ++completed; };
        r.onCancel = [&] { ++cancelled; };
        CHECK(r.IsWaiting() && r.scheme == InputScheme::KeyboardMouse);
        Frame();
        CHECK(r.IsWaiting());
        Frame([] { KeyEvent(Key::K, true); });
        CHECK(!r.IsWaiting() && completed == 1 && got == InputControl(Key::K));
        CHECK(jump.Bindings()[0].parts[0] == InputControl(Key::K));
        CHECK(!jump.IsPressed());                       // поймал переназначение, не действие
        Frame();
        CHECK(jump.IsDown() && !jump.IsPressed());      // всё ещё зажата - не "нажатие"
        Frame([] { KeyEvent(Key::K, false); });
    }
    {
        InputRebind r(jump, 0);
        r.onCancel = [&] { ++cancelled; };
        Frame([] { KeyEvent(Key::Escape, true); });
        CHECK(!r.IsWaiting() && cancelled == 1);
        CHECK(jump.Bindings()[0].parts[0] == InputControl(Key::K));
        Frame([] { KeyEvent(Key::Escape, false); });
    }
    {
        // Составная часть: "влево" вместо A.
        InputRebind r(move, 0, 2);
        Frame([] { KeyEvent(Key::Left, true); });
        CHECK(!r.IsWaiting() && move.Bindings()[0].parts[2] == InputControl(Key::Left));
        Frame([] { KeyEvent(Key::Left, false); });
    }
    {
        // Удаление переназначения из своего колбэка - без падения.
        auto r = std::make_unique<InputRebind>(jump, 0);
        r->onComplete = [&](InputControl) { r.reset(); };
        Frame([] { KeyEvent(Key::L, true); });
        CHECK(r == nullptr && jump.Bindings()[0].parts[0] == InputControl(Key::L));
        Frame([] { KeyEvent(Key::L, false); });
    }
    CHECK(!InputRebind(jump, 7).IsWaiting());           // нет такой привязки

    suite.emplace("Actions: rebind gamepad");
    auto ds = std::make_shared<FakePad>(GamepadModel::DualSense, "rebind-ds");
    ConnectVirtualGamepad(ds);
    Frame();
    {
        InputRebind r(jump, jump.BindingIndex(InputScheme::Gamepad));
        CHECK(r.scheme == InputScheme::Gamepad);
        Frame([] { KeyEvent(Key::M, true); });
        CHECK(r.IsWaiting());                           // клавиатура геймпадной привязке не подходит
        ds->Press(GamepadButton::East);
        Frame([] { KeyEvent(Key::M, false); });
        CHECK(!r.IsWaiting() && jump.Bindings()[1].parts[0] == InputControl(GamepadButton::East));
        ds->Release(GamepadButton::East);
        Frame();
    }
    {
        // Векторная одиночная привязка: крестовина -> DPad, стик -> стик.
        InputRebind r(move, 1);
        ds->state.axes[int(GamepadAxis::LeftX)] = 0.2f;
        Frame();
        CHECK(r.IsWaiting());                           // слабо - не засчитано
        ds->Press(GamepadButton::DPadUp);
        Frame();
        CHECK(!r.IsWaiting() && move.Bindings()[1].parts[0] == InputControl(GamepadControl::DPad));
        ds->Release(GamepadButton::DPadUp);
        Frame();
    }
    {
        InputRebind r(move, 1);
        ds->state.axes[int(GamepadAxis::RightY)] = 0.9f;
        Frame();
        CHECK(!r.IsWaiting() && move.Bindings()[1].parts[0] == InputControl(GamepadControl::RightStick));
        ds->state.axes[int(GamepadAxis::RightY)] = 0.0f;
    }
    ds->alive = false;
    Frame();
}

GameObject* MakeButtonObject(GameObject& root, Math::Vec2 pos, Math::Vec2 size = { 200, 60 }) {
    auto* go = new GameObject();
    auto* rt = go->AddComponent<RectTransform>();
    rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 0 };
    rt->anchoredPosition = pos;
    rt->sizeDelta = size;
    go->SetParent(&root);
    return go;
}

void TestNavigation() {
    std::optional<Test::Suite> suite;
    suite.emplace("UI navigation: FindSelectable");
    GameObject root;
    std::unique_ptr<GameObject> objs[5];
    objs[0].reset(MakeButtonObject(root, { 100, 800 }));
    objs[1].reset(MakeButtonObject(root, { 100, 600 }));
    objs[2].reset(MakeButtonObject(root, { 100, 400 }));
    objs[3].reset(MakeButtonObject(root, { 500, 600 }));
    objs[4].reset(MakeButtonObject(root, { 100, 200 }));
    auto* top    = objs[0]->AddComponent<Button>();
    auto* mid    = objs[1]->AddComponent<Button>();
    auto* bottom = objs[2]->AddComponent<Button>();
    auto* right  = objs[3]->AddComponent<Button>();
    auto* slider = objs[4]->AddComponent<Slider>();

    CHECK(top->FindSelectableOnDown() == mid);
    CHECK(mid->FindSelectableOnDown() == bottom);
    CHECK(mid->FindSelectableOnRight() == right);
    CHECK(right->FindSelectableOnLeft() == mid);
    CHECK(top->FindSelectableOnUp() == nullptr);
    CHECK(top->FindSelectableOnRight() == right);       // единственный справа
    mid->interactable = false;
    CHECK(top->FindSelectableOnDown() == bottom);        // неактивная пропускается
    mid->interactable = true;
    mid->navigation.mode = Navigation::Mode::None;
    CHECK(top->FindSelectableOnDown() == bottom);        // None - не цель
    CHECK(mid->FindSelectableOnDown() == nullptr);       // и не источник
    mid->navigation.mode = Navigation::Mode::Automatic;
    top->navigation.mode = Navigation::Mode::Explicit;
    top->navigation.selectOnUp = bottom;
    CHECK(top->FindSelectableOnUp() == bottom);
    CHECK(top->FindSelectableOnDown() == nullptr);
    top->navigation.mode = Navigation::Mode::Vertical;
    CHECK(top->FindSelectableOnRight() == nullptr && top->FindSelectableOnDown() == mid);
    top->navigation.mode = Navigation::Mode::Automatic;
    objs[3]->SetActive(false);
    CHECK(mid->FindSelectableOnRight() == nullptr);      // неактивный объект
    objs[3]->SetActive(true);
    GameObject otherRoot;
    std::unique_ptr<GameObject> other(MakeButtonObject(otherRoot, { 100, 500 }));
    other->AddComponent<Button>();
    CHECK(mid->FindSelectableOnDown() == bottom);        // другой Canvas не участвует

    suite.emplace("UI navigation: EventSystem");
    EventSystem es;
    int clicks = 0, cancels = 0;
    mid->onClick = [&] { ++clicks; };
    es.onCancel = [&] { ++cancels; };
    CHECK(es.Move(MoveDirection::Down));                 // ничего не выбрано - выбрать первый
    CHECK(es.Selected() == objs[0].get() && top->IsSelected());
    CHECK(top->CurrentState() == Selectable::State::Selected);
    CHECK(es.Move(MoveDirection::Down) && es.Selected() == objs[1].get());
    es.Submit();
    CHECK(clicks == 1);
    int rightClicks = 0;
    mid->onRightClick = [&] { ++rightClicks; };
    mid->OnPointerRightClick();
    CHECK(rightClicks == 1 && clicks == 1);
    mid->interactable = false;
    mid->OnPointerRightClick();
    CHECK(rightClicks == 1);
    mid->interactable = true;
    CHECK(!es.Move(MoveDirection::Left));                // слева никого
    es.Cancel();
    CHECK(cancels == 1);

    // Слайдер: вдоль - значение, поперёк - выделение.
    slider->minValue = 0; slider->maxValue = 1; slider->value = 0.5f;
    float changed = -1.0f;
    slider->onValueChanged = [&](float v) { changed = v; };
    es.SetSelected(objs[4].get());
    CHECK(es.Move(MoveDirection::Right) && Near(slider->value, 0.6f) && Near(changed, 0.6f));
    CHECK(es.Selected() == objs[4].get());
    slider->wholeNumbers = true; slider->maxValue = 10; slider->value = 3;
    es.Move(MoveDirection::Left);
    CHECK(Near(slider->value, 2.0f));
    CHECK(es.Move(MoveDirection::Up) && es.Selected() == objs[2].get());

    // firstSelected задан.
    es.SetSelected(nullptr);
    es.firstSelected = objs[3].get();
    es.Submit();                                          // первое нажатие только выбирает
    CHECK(es.Selected() == objs[3].get());

    suite.emplace("UI navigation: input + repeat");
    es.SetSelected(objs[0].get());
    auto step = [&](const std::function<void()>& inject, float dt = 0.1f) {
        Frame(inject, dt);
        es.OnUpdate(dt);
    };
    step([] { KeyEvent(Key::Down, true); });
    CHECK(es.Selected() == objs[1].get());
    step({});                                             // 0.1 с удержания - без повтора
    step({});
    step({});
    CHECK(es.Selected() == objs[1].get());
    step({}, 0.2f);                                       // за 0.4 с - повтор
    CHECK(es.Selected() == objs[2].get());
    step({});                                             // дальше - каждые 0.1 с
    CHECK(es.Selected() == objs[4].get());
    step([] { KeyEvent(Key::Down, false); });
    es.SetSelected(objs[2].get());
    step([] { KeyEvent(Key::Up, true); });
    CHECK(es.Selected() == objs[1].get());
    step([] { KeyEvent(Key::Up, false); KeyEvent(Key::Enter, true); });
    CHECK(clicks == 2);
    step([] { KeyEvent(Key::Enter, false); KeyEvent(Key::Escape, true); });
    CHECK(cancels == 2);
    step([] { KeyEvent(Key::Escape, false); });

    auto ds = std::make_shared<FakePad>(GamepadModel::DualSense, "nav-ds");
    ConnectVirtualGamepad(ds);
    step({});
    ds->Press(GamepadButton::DPadDown);
    step({});
    CHECK(es.Selected() == objs[2].get());
    ds->Release(GamepadButton::DPadDown);
    ds->state.axes[int(GamepadAxis::LeftY)] = 1.0f;       // стик вверх
    step({});
    CHECK(es.Selected() == objs[1].get());
    ds->state.axes[int(GamepadAxis::LeftY)] = 0.0f;
    ds->Press(GamepadButton::South);                       // Cross = Confirm
    step({});
    CHECK(clicks == 3);
    ds->Release(GamepadButton::South);
    ds->alive = false;
    step({});
}

void TestTextInput() {
    Test::Suite s("UI text input");
    GameObject object;
    Text label;
    auto* input = object.AddComponent<Fire2D::UI::TextInput>();
    input->label = &label;
    input->text = "1";
    EventSystem events;
    int submits = 0;
    int changes = 0;
    int editEnds = 0;
    std::string edited;
    input->onSubmit = [&](const std::string&) { ++submits; };
    input->onEditEnd = [&](const std::string&) { ++editEnds; };
    input->onValueChanged = [&](const std::string& value) { ++changes; edited = value; };

    events.SetSelected(&object);
    CHECK(input->IsEditing());
    Frame([] {
        Input::detail::OnChar('2');
        Input::detail::OnChar('3');
    });
    input->OnUpdate(kDt);
    CHECK(input->text == "1");
    CHECK(label.text == "23|");
    events.Submit();
    CHECK(input->text == "23" && submits == 1 && changes == 2);

    events.SetSelected(nullptr);
    events.SetSelected(&object);
    Frame([] { Input::detail::OnChar('9'); });
    input->OnUpdate(kDt);
    events.Cancel();
    CHECK(input->text == "23" && !input->IsEditing());

    input->selectAllOnFocus = false;
    events.SetSelected(nullptr);
    events.SetSelected(&object);
    Frame([] { Input::detail::OnChar(0x0416); });
    input->OnUpdate(kDt);
    events.Submit();
    CHECK(input->text == "23\xD0\x96");

    events.SetSelected(nullptr);
    events.SetSelected(&object);
    Frame([] { KeyEvent(Key::Backspace, true); });
    CHECK(input->IsEditing());
    CHECK(Input::IsKeyPressed(Input::Key::Backspace));
    input->OnUpdate(kDt);
    CHECK(changes == 5);
    CHECK_MSG(edited.size() == 2, std::to_string(edited.size()).c_str());
    CHECK_MSG(label.text == "23|", label.text.c_str());
    events.Submit();
    CHECK_MSG(input->text == "23", input->text.c_str());
    CHECK(submits == 3);
    KeyEvent(Key::Backspace, false);

    events.SetSelected(nullptr);
    events.SetSelected(&object);
    Frame([] { Input::detail::OnChar('7'); });
    input->OnUpdate(kDt);
    events.SetSelected(nullptr);
    CHECK(input->text == "237" && submits == 3 && editEnds == 1);
    events.SetSelected(&object);
    events.Submit();
    CHECK(submits == 4 && editEnds == 1);

    Frame([] { Input::detail::OnChar('x'); });
    CHECK(Input::TextInput().size() == 1 && Input::TextInput()[0] == 'x');
    Frame({});
    CHECK(Input::TextInput().empty());
}

void TestTextInputCaret() {
    Test::Suite s("UI text input: caret and selection");
    GameObject object;
    Text label;
    auto* input = object.AddComponent<Fire2D::UI::TextInput>();
    input->label = &label;
    input->selectAllOnFocus = false;
    input->text = "12";
    EventSystem events;
    events.SetSelected(&object);

    auto tap = [&](Key key) {
        Frame([&] { KeyEvent(key, true); });
        input->OnUpdate(kDt);
        KeyEvent(key, false);
    };
    auto type = [&](uint32_t cp) {
        Frame([&] { Input::detail::OnChar(cp); });
        input->OnUpdate(kDt);
    };
    auto refocus = [&] {
        events.SetSelected(nullptr);
        events.SetSelected(&object);
    };

    tap(Key::Left);
    CHECK(label.text == "1|2");
    type('X');
    events.Submit();
    CHECK(input->text == "1X2");

    refocus();
    tap(Key::Home);
    type('0');
    events.Submit();
    CHECK(input->text == "01X2");

    refocus();
    tap(Key::End);
    type('3');
    events.Submit();
    CHECK(input->text == "01X23");

    refocus();
    tap(Key::Left);
    tap(Key::Left);
    tap(Key::Backspace);
    events.Submit();
    CHECK(input->text == "0123");

    refocus();
    tap(Key::Home);
    tap(Key::Right);
    tap(Key::Right);
    tap(Key::Delete);
    events.Submit();
    CHECK(input->text == "013");

    refocus();
    KeyEvent(Key::LCtrl, true);
    tap(Key::A);
    KeyEvent(Key::LCtrl, false);
    type('9');
    events.Submit();
    CHECK(input->text == "9");

    refocus();
    KeyEvent(Key::LShift, true);
    tap(Key::Left);
    KeyEvent(Key::LShift, false);
    type('8');
    events.Submit();
    CHECK(input->text == "8");

    input->SetText("\xD0\x96");
    refocus();
    tap(Key::Left);
    type('A');
    events.Submit();
    CHECK(input->text == "A\xD0\x96");

    refocus();
    tap(Key::End);
    tap(Key::Backspace);
    events.Submit();
    CHECK(input->text == "A");

    Canvas canvas;
    GameObject fieldObject;
    GameObject buttonObject;
    fieldObject.SetParent(&canvas);
    buttonObject.SetParent(&canvas);
    auto* fieldInput = fieldObject.AddComponent<Fire2D::UI::TextInput>();
    buttonObject.AddComponent<Button>();
    auto* fieldRect = fieldObject.AddComponent<RectTransform>();
    auto* buttonRect = buttonObject.AddComponent<RectTransform>();
    fieldRect->anchorMin = fieldRect->anchorMax = fieldRect->pivot = { 0, 0 };
    buttonRect->anchorMin = buttonRect->anchorMax = buttonRect->pivot = { 0, 0 };
    fieldRect->anchoredPosition = { 100, 0 };
    buttonRect->anchoredPosition = { 0, 0 };
    EventSystem navigation;
    navigation.SetSelected(&fieldObject);
    Frame([] { KeyEvent(Key::Left, true); });
    fieldInput->OnUpdate(kDt);
    navigation.OnUpdate(kDt);
    CHECK(navigation.Selected() == &fieldObject);
    fieldInput->OnSubmit();
    KeyEvent(Key::Left, false);
    Frame([] { KeyEvent(Key::Left, true); });
    navigation.OnUpdate(kDt);
    CHECK(navigation.Selected() == &buttonObject);
    KeyEvent(Key::Left, false);
}

} // namespace

void RunInputActionTests() {
    TestControls();
    TestKeyboardActions();
    TestGamepadActions();
    TestOverrides();
    TestRebind();
    TestNavigation();
    TestTextInput();
    TestTextInputCaret();
}
