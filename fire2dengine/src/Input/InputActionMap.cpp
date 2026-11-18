#include "Fire2D/Input/InputActionMap.h"

#include "Fire2D/Input/Input.h"
#include "ActionRegistry.h"

#include <cstdlib>

namespace Fire2D::Input {

namespace {

const char* PartName(BindingKind kind, int part) {
    static constexpr const char* kAxis[]   = { "negative", "positive" };
    static constexpr const char* kVector[] = { "up", "down", "left", "right" };
    if (kind == BindingKind::Axis)   return part < 2 ? kAxis[part] : "";
    if (kind == BindingKind::Vector) return part < 4 ? kVector[part] : "";
    return "";
}

int PartIndex(BindingKind kind, std::string_view name) {
    for (int i = 0; i < 4; ++i) {
        const char* n = PartName(kind, i);
        if (*n && name == n) return i;
    }
    return -1;
}

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back()  == ' ' || s.back()  == '\t' || s.back()  == '\r')) s.remove_suffix(1);
    return s;
}

bool ParseIndex(std::string_view s, int& out) {
    if (s.empty() || s.size() > 4) return false;
    int v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    out = v;
    return true;
}

} // namespace

InputActionMap::InputActionMap(std::string name) : m_Name(std::move(name)) {
    RegisterActionMap(this);
}

InputActionMap::~InputActionMap() {
    UnregisterActionMap(this);
}

InputAction& InputActionMap::Add(std::string name, ActionType type) {
    m_Actions.push_back(std::unique_ptr<InputAction>(new InputAction(*this, std::move(name), type)));
    return *m_Actions.back();
}

InputAction& InputActionMap::AddButton(std::string name)  { return Add(std::move(name), ActionType::Button); }
InputAction& InputActionMap::AddAxis(std::string name)    { return Add(std::move(name), ActionType::Axis); }
InputAction& InputActionMap::AddVector2(std::string name) { return Add(std::move(name), ActionType::Vector2); }

InputAction* InputActionMap::Find(std::string_view name) const {
    for (const auto& a : m_Actions)
        if (a->Name() == name) return a.get();
    return nullptr;
}

void InputActionMap::Enable() {
    if (m_Enabled) return;
    m_Enabled = true;
    m_SuppressEdges = true;
}

void InputActionMap::Disable() {
    m_Enabled = false;
    for (auto& a : m_Actions) a->Reset();
}

void InputActionMap::Update(float dt) {
    if (!m_Enabled) return;
    // Нажатие сейчас ловит переназначение - действия молчат, а когда оно
    // закончится, уже зажатая кнопка не даст IsPressed.
    if (IsInputCapturedByRebind()) {
        for (auto& a : m_Actions) a->Reset();
        m_SuppressEdges = true;
        return;
    }
    for (auto& a : m_Actions) {
        if (a->Update(dt, useKeyboardMouse, gamepadSlot, m_SuppressEdges)) {
            m_Scheme  = a->LastScheme();
            m_Gamepad = a->LastGamepad();
        }
    }
    m_SuppressEdges = false;
}

InputScheme InputActionMap::CurrentScheme() const {
    const InputScheme fallback = useKeyboardMouse ? InputScheme::KeyboardMouse : InputScheme::Gamepad;
    if (m_Scheme == InputScheme::None) return fallback;
    // Геймпад отключили - подсказки возвращаются к клавиатуре.
    if (m_Scheme == InputScheme::Gamepad && useKeyboardMouse && !CurrentGamepad()) return InputScheme::KeyboardMouse;
    return m_Scheme;
}

Gamepad* InputActionMap::CurrentGamepad() const {
    if (gamepadSlot == kNoGamepad) return nullptr;
    if (m_Gamepad && m_Gamepad->IsConnected() && (gamepadSlot < 0 || m_Gamepad->Slot() == gamepadSlot))
        return m_Gamepad;
    Gamepad* pad = gamepadSlot >= 0 ? GetGamepad(gamepadSlot) : PrimaryGamepad();
    return pad->IsConnected() ? pad : nullptr;
}

std::string InputActionMap::SaveOverrides() const {
    std::string out;
    for (const auto& a : m_Actions) {
        const auto& bindings = a->Bindings();
        for (size_t bi = 0; bi < bindings.size(); ++bi) {
            const InputBinding& b = bindings[bi];
            for (int p = 0; p < b.PartCount(); ++p) {
                if (b.parts[p] == b.defaults[p]) continue;
                out += a->Name() + "/" + std::to_string(bi);
                if (b.kind != BindingKind::Single) out += std::string("/") + PartName(b.kind, p);
                out += "=" + b.parts[p].ToString() + "\n";
            }
        }
    }
    return out;
}

int InputActionMap::LoadOverrides(std::string_view text) {
    int applied = 0;
    while (!text.empty()) {
        const size_t nl = text.find('\n');
        std::string_view line = Trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (line.empty() || line.front() == '#') continue;

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = Trim(line.substr(0, eq));
        InputControl control;
        if (!InputControl::Parse(Trim(line.substr(eq + 1)), control)) continue;

        // "Action/binding[/part]"
        const size_t s1 = key.find('/');
        if (s1 == std::string_view::npos) continue;
        InputAction* action = Find(key.substr(0, s1));
        if (!action) continue;
        std::string_view rest = key.substr(s1 + 1);
        const size_t s2 = rest.find('/');
        int index = 0;
        if (!ParseIndex(rest.substr(0, s2), index)) continue;
        auto& bindings = action->Bindings();
        if (index >= int(bindings.size())) continue;
        InputBinding& b = bindings[size_t(index)];
        int part = 0;
        if (b.kind != BindingKind::Single) {
            if (s2 == std::string_view::npos) continue;
            part = PartIndex(b.kind, rest.substr(s2 + 1));
            if (part < 0) continue;
        } else if (s2 != std::string_view::npos) {
            continue;
        }
        b.parts[part] = control;
        ++applied;
    }
    return applied;
}

void InputActionMap::ResetOverrides() {
    for (auto& a : m_Actions)
        for (InputBinding& b : a->Bindings())
            for (int p = 0; p < 4; ++p) b.parts[p] = b.defaults[p];
}

} // namespace Fire2D::Input
