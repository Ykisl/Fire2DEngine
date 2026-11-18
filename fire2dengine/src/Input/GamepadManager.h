#pragma once

// Слоты геймпадов: подключение/отключение устройств из бэкендов, привязка
// переподключённого устройства к прежнему слоту, кадровое обновление,
// "текущий" геймпад, слушатели подключений.

#include "Fire2D/Input/Input.h"
#include "GamepadBackend.h"

#include <memory>
#include <utility>
#include <vector>

namespace Fire2D::Input {

class GamepadManager {
public:
    static GamepadManager& Instance();

    void Init();
    void Shutdown();
    void Update(float dt);

    Gamepad* Get(int slot);
    Gamepad* Primary();
    int      Count() const;

    int  AddListener(GamepadConnectionCallback cb);
    void RemoveListener(int id);

    Gamepad* ConnectVirtual(std::shared_ptr<IGamepadDevice> device);

private:
    GamepadManager();
    ~GamepadManager();

    Gamepad* Assign(const std::shared_ptr<IGamepadDevice>& device);
    int      ChooseSlot(const std::string& identity) const;
    void     Notify(Gamepad& pad, bool connected);

    std::unique_ptr<Gamepad> m_Pads[kMaxGamepads];
    std::unique_ptr<Gamepad> m_Empty;            // GetGamepad(вне диапазона)
    std::vector<std::unique_ptr<IGamepadBackend>> m_Backends;
    std::vector<std::shared_ptr<IGamepadDevice>>  m_Pending;   // ещё не готовы / нет свободного слота
    std::vector<std::pair<int, GamepadConnectionCallback>> m_Listeners;
    int  m_NextListenerId = 1;
    int  m_Primary = -1;
    bool m_Initialized = false;
};

} // namespace Fire2D::Input
