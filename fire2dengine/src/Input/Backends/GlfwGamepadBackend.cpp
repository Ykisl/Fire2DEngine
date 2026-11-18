// GLFW: всё, что не взяли свои драйверы и XInput, - через маппинги базы SDL,
// встроенной в GLFW (кнопки и оси, без вибрации/LED/сенсоров). Семейство и
// модель - по VID/PID из GUID джойстика (в браузере - из имени).

#include "../GamepadBackend.h"

#include "Fire2D/Input/GamepadDb.h"

#include <GLFW/glfw3.h>

#include <array>
#include <unordered_map>

namespace Fire2D::Input {

namespace {

class GlfwDevice final : public IGamepadDevice {
public:
    GlfwDevice(int jid, GamepadInfo info, std::string identity)
        : m_Jid(jid), m_Info(std::move(info)), m_Identity(std::move(identity)) {}

    const GamepadInfo& Info() const override { return m_Info; }
    std::string Identity() const override { return m_Identity; }
    bool IsAlive() const override { return !m_Dead; }
    void Kill() { m_Dead = true; }

    void Snapshot(GamepadFrame& out) override {
        GLFWgamepadstate s{};
        if (m_Dead || !glfwGetGamepadState(m_Jid, &s)) {
            m_Dead = true;
            return;
        }
        using B = GamepadButton;
        static constexpr B kMap[GLFW_GAMEPAD_BUTTON_LAST + 1] = {
            B::South, B::East, B::West, B::North,          // A B X Y (позиционно)
            B::LeftShoulder, B::RightShoulder,
            B::Back, B::Start, B::Guide,
            B::LeftStick, B::RightStick,
            B::DPadUp, B::DPadRight, B::DPadDown, B::DPadLeft,
        };
        GamepadState& st = out.state;
        for (int b = 0; b <= GLFW_GAMEPAD_BUTTON_LAST; ++b)
            if (s.buttons[b] == GLFW_PRESS) st.buttons |= ButtonBit(kMap[b]);
        // GLFW: Y вниз, триггеры [-1, 1].
        st.axes[(int)GamepadAxis::LeftX]  =  s.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        st.axes[(int)GamepadAxis::LeftY]  = -s.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        st.axes[(int)GamepadAxis::RightX] =  s.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        st.axes[(int)GamepadAxis::RightY] = -s.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];
        st.axes[(int)GamepadAxis::LeftTrigger]  = (s.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] + 1.0f) * 0.5f;
        st.axes[(int)GamepadAxis::RightTrigger] = (s.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] + 1.0f) * 0.5f;
    }

private:
    int         m_Jid;
    GamepadInfo m_Info;
    std::string m_Identity;
    bool        m_Dead = false;
};

class GlfwGamepadBackend final : public IGamepadBackend {
public:
    explicit GlfwGamepadBackend(bool skipXInput) : m_SkipXInput(skipXInput) {}
    const char* Name() const override { return "GLFW"; }

    void Update(std::vector<std::shared_ptr<IGamepadDevice>>& added, const GamepadClaims& claims) override {
        // Сколько GLFW-джойстиков каждого VID/PID уже "съедено" полными бэкендами.
        std::unordered_map<uint32_t, int> skipped;
        for (int jid = 0; jid <= GLFW_JOYSTICK_LAST; ++jid) {
            auto& dev = m_Devices[jid];
            const bool present = glfwJoystickPresent(jid) && glfwJoystickIsGamepad(jid);
            if (dev && (!present || !dev->IsAlive())) {
                dev->Kill();
                dev.reset();
            }
            if (!present) continue;

            std::string guid;
#ifndef __EMSCRIPTEN__
            if (const char* g = glfwGetJoystickGUID(jid)) guid = g;
#endif
            if (m_SkipXInput && GamepadDb::IsXInputGuid(guid)) continue;   // их ведёт XInput-бэкенд
            const char* padName = glfwGetGamepadName(jid);
            const char* joyName = glfwGetJoystickName(jid);

            GamepadInfo info;
            info.backend = GamepadBackend::Generic;
            if (!GamepadDb::ParseGlfwGuid(guid, info.vendorId, info.productId) && joyName)
                GamepadDb::ParseVidPidFromName(joyName, info.vendorId, info.productId);

            if (info.vendorId) {
                int& n = skipped[GamepadClaims::Key(info.vendorId, info.productId)];
                if (n < claims.Count(info.vendorId, info.productId)) {
                    ++n;                           // дубликат устройства HID / XInput
                    if (dev) { dev->Kill(); dev.reset(); }
                    continue;
                }
            }
            if (dev) continue;

            GamepadDb::Describe(info);
            if (info.name.empty()) info.name = padName ? padName : joyName ? joyName : "Gamepad";
            dev = std::make_shared<GlfwDevice>(jid, std::move(info),
                                               "glfw/" + (guid.empty() ? std::to_string(jid) : guid));
            added.push_back(dev);
        }
    }

    void Shutdown() override {
        for (auto& d : m_Devices)
            if (d) { d->Kill(); d.reset(); }
    }

private:
    bool m_SkipXInput;
    std::array<std::shared_ptr<GlfwDevice>, GLFW_JOYSTICK_LAST + 1> m_Devices;
};

} // namespace

std::unique_ptr<IGamepadBackend> CreateGlfwGamepadBackend(bool skipXInputDevices) {
    return std::make_unique<GlfwGamepadBackend>(skipXInputDevices);
}

} // namespace Fire2D::Input
