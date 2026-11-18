// XInput (Windows): Xbox-контроллеры и XInput-совместимые пады. DLL грузится
// динамически (xinput1_4 -> 1_3 -> 9_1_0): скрытые функции по ординалам дают
// кнопку Guide (100) и VID/PID (108) - по ним модель (360 / One / Elite / Series).

#include "../GamepadBackend.h"

#if defined(_WIN32) && !defined(__EMSCRIPTEN__)

#include "Fire2D/Input/GamepadDb.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace Fire2D::Input {

namespace {

using Clock = std::chrono::steady_clock;

struct CapabilitiesEx {
    XINPUT_CAPABILITIES caps;
    WORD  vendorId;
    WORD  productId;
    WORD  productVersion;
    WORD  unknown1;
    DWORD unknown2;
};

// GetStateEx пишет на DWORD больше, чем XINPUT_STATE.
struct StateEx {
    XINPUT_STATE state;
    DWORD        padding;
};

struct XInputApi {
    using GetStateFn   = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    using SetStateFn   = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);
    using GetCapsExFn  = DWORD(WINAPI*)(DWORD, DWORD, DWORD, CapabilitiesEx*);
    using GetBatteryFn = DWORD(WINAPI*)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION*);

    HMODULE      dll        = nullptr;
    GetStateFn   getState   = nullptr;
    bool         hasGuide   = false;
    SetStateFn   setState   = nullptr;
    GetCapsExFn  getCapsEx  = nullptr;
    GetBatteryFn getBattery = nullptr;

    ~XInputApi() { if (dll) FreeLibrary(dll); }

    bool Load() {
        for (const wchar_t* name : { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" }) {
            dll = LoadLibraryW(name);
            if (dll) break;
        }
        if (!dll) return false;
        getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void*>(GetProcAddress(dll, MAKEINTRESOURCEA(100))));
        hasGuide = getState != nullptr;
        if (!getState) getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void*>(GetProcAddress(dll, "XInputGetState")));
        setState   = reinterpret_cast<SetStateFn>(reinterpret_cast<void*>(GetProcAddress(dll, "XInputSetState")));
        getCapsEx  = reinterpret_cast<GetCapsExFn>(reinterpret_cast<void*>(GetProcAddress(dll, MAKEINTRESOURCEA(108))));
        getBattery = reinterpret_cast<GetBatteryFn>(reinterpret_cast<void*>(GetProcAddress(dll, "XInputGetBatteryInformation")));
        return getState != nullptr;
    }
};

float Thumb(SHORT v) { return std::clamp(float(v) / 32767.0f, -1.0f, 1.0f); }

class XInputDevice final : public IGamepadDevice {
public:
    XInputDevice(std::shared_ptr<XInputApi> api, DWORD index) : m_Api(std::move(api)), m_Index(index) {
        m_Info.backend = GamepadBackend::XInput;
        m_Info.family  = GamepadFamily::Xbox;
        CapabilitiesEx caps{};
        if (m_Api->getCapsEx && m_Api->getCapsEx(1, index, 0, &caps) == ERROR_SUCCESS) {
            m_Info.vendorId  = caps.vendorId;
            m_Info.productId = caps.productId;
        }
        GamepadDb::Describe(m_Info);
        if (m_Info.family == GamepadFamily::Unknown) m_Info.family = GamepadFamily::Xbox;   // XInput = Xbox-раскладка
        if (m_Info.name.empty()) m_Info.name = "XInput Controller";
        m_Info.features = uint32_t(GamepadFeature::Rumble);
        if (m_Api->getBattery) m_Info.features |= GamepadFeature::Battery;
        m_Identity = "xinput/" + std::to_string(index);
    }

    const GamepadInfo& Info() const override { return m_Info; }
    std::string Identity() const override { return m_Identity; }
    bool IsAlive() const override { return !m_Dead; }

    void Snapshot(GamepadFrame& out) override {
        StateEx s{};
        if (m_Api->getState(m_Index, &s.state) != ERROR_SUCCESS) {
            m_Dead = true;
            out.state = m_State;
            return;
        }
        const XINPUT_GAMEPAD& g = s.state.Gamepad;
        GamepadState& st = m_State;
        using B = GamepadButton;
        struct Map { WORD mask; B button; };
        static constexpr Map kMap[] = {
            { XINPUT_GAMEPAD_A, B::South }, { XINPUT_GAMEPAD_B, B::East },
            { XINPUT_GAMEPAD_X, B::West },  { XINPUT_GAMEPAD_Y, B::North },
            { XINPUT_GAMEPAD_LEFT_SHOULDER, B::LeftShoulder }, { XINPUT_GAMEPAD_RIGHT_SHOULDER, B::RightShoulder },
            { XINPUT_GAMEPAD_LEFT_THUMB, B::LeftStick }, { XINPUT_GAMEPAD_RIGHT_THUMB, B::RightStick },
            { XINPUT_GAMEPAD_BACK, B::Back }, { XINPUT_GAMEPAD_START, B::Start }, { 0x0400, B::Guide },
            { XINPUT_GAMEPAD_DPAD_UP, B::DPadUp }, { XINPUT_GAMEPAD_DPAD_DOWN, B::DPadDown },
            { XINPUT_GAMEPAD_DPAD_LEFT, B::DPadLeft }, { XINPUT_GAMEPAD_DPAD_RIGHT, B::DPadRight },
        };
        st.buttons = 0;
        for (const auto& m : kMap)
            if (g.wButtons & m.mask) st.buttons |= ButtonBit(m.button);
        st.axes[(int)GamepadAxis::LeftX]  = Thumb(g.sThumbLX);
        st.axes[(int)GamepadAxis::LeftY]  = Thumb(g.sThumbLY);     // XInput: Y вверх
        st.axes[(int)GamepadAxis::RightX] = Thumb(g.sThumbRX);
        st.axes[(int)GamepadAxis::RightY] = Thumb(g.sThumbRY);
        st.axes[(int)GamepadAxis::LeftTrigger]  = g.bLeftTrigger / 255.0f;
        st.axes[(int)GamepadAxis::RightTrigger] = g.bRightTrigger / 255.0f;

        const auto now = Clock::now();
        if (m_Api->getBattery && now >= m_NextBattery) {
            m_NextBattery = now + std::chrono::seconds(5);
            XINPUT_BATTERY_INFORMATION bi{};
            if (m_Api->getBattery(m_Index, BATTERY_DEVTYPE_GAMEPAD, &bi) == ERROR_SUCCESS) {
                if (bi.BatteryType == BATTERY_TYPE_WIRED) {
                    st.battery = { BatteryState::Wired, -1.0f };
                } else if (bi.BatteryType == BATTERY_TYPE_ALKALINE || bi.BatteryType == BATTERY_TYPE_NIMH) {
                    static constexpr float kLevels[4] = { 0.05f, 0.25f, 0.6f, 1.0f };
                    st.battery = { BatteryState::Discharging, kLevels[std::min<int>(bi.BatteryLevel, 3)] };
                } else {
                    st.battery = {};
                }
            }
        }
        out.state = st;
    }

    void SetOutput(const GamepadOutput& out) override {
        if (!m_Api->setState) return;
        const WORD low  = WORD(std::lround(std::clamp(out.rumbleLow, 0.0f, 1.0f) * 65535.0f));
        const WORD high = WORD(std::lround(std::clamp(out.rumbleHigh, 0.0f, 1.0f) * 65535.0f));
        if (low == m_Low && high == m_High && m_SentOnce) return;
        XINPUT_VIBRATION v{ low, high };
        m_Api->setState(m_Index, &v);
        m_Low = low; m_High = high; m_SentOnce = true;
    }

private:
    std::shared_ptr<XInputApi> m_Api;
    DWORD        m_Index;
    GamepadInfo  m_Info;
    std::string  m_Identity;
    GamepadState m_State;
    bool         m_Dead = false;
    Clock::time_point m_NextBattery{};
    WORD         m_Low = 0, m_High = 0;
    bool         m_SentOnce = false;
};

class XInputBackend final : public IGamepadBackend {
public:
    explicit XInputBackend(std::shared_ptr<XInputApi> api) : m_Api(std::move(api)) {}
    const char* Name() const override { return m_Api->hasGuide ? "XInput" : "XInput (no Guide)"; }

    void Update(std::vector<std::shared_ptr<IGamepadDevice>>& added, const GamepadClaims&) override {
        const auto now = Clock::now();
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
            auto dev = m_Devices[i].lock();
            if (dev && dev->IsAlive()) continue;
            // XInputGetState на пустом слоте дорогой - пустые слоты раз в секунду.
            if (now < m_NextProbe[i]) continue;
            StateEx s{};
            if (m_Api->getState(i, &s.state) != ERROR_SUCCESS) {
                m_NextProbe[i] = now + std::chrono::seconds(1);
                continue;
            }
            auto created = std::make_shared<XInputDevice>(m_Api, i);
            m_Devices[i] = created;
            added.push_back(std::move(created));
        }
    }

private:
    std::shared_ptr<XInputApi> m_Api;
    std::array<std::weak_ptr<XInputDevice>, XUSER_MAX_COUNT> m_Devices;
    std::array<Clock::time_point, XUSER_MAX_COUNT> m_NextProbe{};
};

} // namespace

std::unique_ptr<IGamepadBackend> CreateXInputBackend() {
    auto api = std::make_shared<XInputApi>();
    if (!api->Load()) return nullptr;
    return std::make_unique<XInputBackend>(std::move(api));
}

} // namespace Fire2D::Input

#else

namespace Fire2D::Input {
std::unique_ptr<IGamepadBackend> CreateXInputBackend() { return nullptr; }
}

#endif
