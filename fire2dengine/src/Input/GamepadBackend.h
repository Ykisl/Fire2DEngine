#pragma once

// Бэкенд геймпадов - источник устройств одного вида (свои HID-драйверы,
// XInput, GLFW). Менеджер опрашивает бэкенды раз в кадр в порядке приоритета:
// HID (полный доступ к железу) -> XInput -> GLFW (всё остальное по базе SDL).

#include "Fire2D/Input/GamepadDevice.h"

#include <memory>
#include <unordered_map>
#include <vector>

namespace Fire2D::Input {

// Устройства, уже занятые "полными" бэкендами, по VID/PID: GLFW видит тот же
// DualSense через DirectInput и должен его пропустить.
struct GamepadClaims {
    std::unordered_map<uint32_t, int> counts;

    static uint32_t Key(uint16_t vid, uint16_t pid) { return uint32_t(vid) << 16 | pid; }
    void Add(uint16_t vid, uint16_t pid) { if (vid) ++counts[Key(vid, pid)]; }
    int  Count(uint16_t vid, uint16_t pid) const {
        auto it = counts.find(Key(vid, pid));
        return it == counts.end() ? 0 : it->second;
    }
};

class IGamepadBackend {
public:
    virtual ~IGamepadBackend() = default;
    virtual const char* Name() const = 0;
    // Новые устройства -> added (могут быть ещё не IsReady). claims - VID/PID
    // устройств других бэкендов, живых на этот момент.
    virtual void Update(std::vector<std::shared_ptr<IGamepadDevice>>& added,
                        const GamepadClaims& claims) = 0;
    // Остановить потоки, закрыть устройства.
    virtual void Shutdown() {}
};

// nullptr - бэкенда нет на этой платформе.
std::unique_ptr<IGamepadBackend> CreateHidGamepadBackend();
std::unique_ptr<IGamepadBackend> CreateXInputBackend();
std::unique_ptr<IGamepadBackend> CreateGlfwGamepadBackend(bool skipXInputDevices);

} // namespace Fire2D::Input
