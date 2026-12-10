#include "GamepadManager.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/GamepadDb.h"

#include <algorithm>
#include <cstdio>

namespace Fire2D::Input {

GamepadManager& GamepadManager::Instance() {
    static GamepadManager s_Manager;
    return s_Manager;
}

GamepadManager::GamepadManager() {
    for (int i = 0; i < kMaxGamepads; ++i) m_Pads[i].reset(new Gamepad(i));
    m_Empty.reset(new Gamepad(-1));
}

GamepadManager::~GamepadManager() {
    Shutdown();
}

void GamepadManager::Init() {
    if (m_Initialized) return;
    m_Initialized = true;

    // Порядок = приоритет: свой HID-драйвер забирает устройство раньше, чем его
    // увидит GLFW (тот же DualSense виден через DirectInput).
    if (auto hid = CreateHidGamepadBackend()) m_Backends.push_back(std::move(hid));
    [[maybe_unused]] bool haveXInput = false;
    if (auto xi = CreateXInputBackend()) {
        m_Backends.push_back(std::move(xi));
        haveXInput = true;
    }
#ifdef FIRE2D_HAS_GLFW
    if (auto glfw = CreateGlfwGamepadBackend(haveXInput)) m_Backends.push_back(std::move(glfw));
#endif

    std::string names;
    for (auto& b : m_Backends) names += std::string(names.empty() ? "" : ", ") + b->Name();
    FIRE2D_INFO("Gamepads: backends " + (names.empty() ? std::string("none") : names));

    // Устройства, подключённые до старта, - сразу (HID готовятся в своих потоках).
    Update(0.0f);
}

void GamepadManager::Shutdown() {
    // Отпустить железо в нейтральное состояние - вид подключения: вибрация,
    // эффекты триггеров, лайтбар и индикатор игрока переживают выход из игры,
    // если их не сбросить (DualSense держал цвет игры до выключения). Последний
    // репорт поток HID отправляет принудительно при остановке.
    for (auto& pad : m_Pads) {
        if (!pad->IsConnected()) continue;
        pad->ResetOutputToDefaults();
        pad->PushOutput();
        pad->Detach();
        pad->m_DisconnectedThisFrame = false;
    }
    m_Pending.clear();
    for (auto& b : m_Backends) b->Shutdown();
    m_Backends.clear();
    m_Primary = -1;
    m_Initialized = false;
}

void GamepadManager::Update(float dt) {
    for (auto& pad : m_Pads) pad->ClearFrameFlags();

    // 1. Новые устройства. claims - всё живое у полных бэкендов (включая только
    //    что найденные в этом же проходе), чтобы GLFW не взял дубликат.
    GamepadClaims claims;
    auto claim = [&claims](const std::shared_ptr<IGamepadDevice>& d) {
        if (!d || !d->IsAlive()) return;
        // У неготового устройства Info() - предварительное описание: VID/PID и
        // бэкенд известны сразу (по ним и дедуп), остальное - после инициализации.
        const GamepadInfo& info = d->Info();
        if (info.backend == GamepadBackend::Hid || info.backend == GamepadBackend::XInput)
            claims.Add(info.vendorId, info.productId);
    };
    for (auto& pad : m_Pads)
        if (pad->IsConnected()) claim(pad->m_Device);
    for (auto& d : m_Pending) claim(d);

    for (auto& backend : m_Backends) {
        std::vector<std::shared_ptr<IGamepadDevice>> added;
        backend->Update(added, claims);
        for (auto& d : added) {
            claim(d);
            m_Pending.push_back(std::move(d));
        }
    }

    // 2. Отключившиеся.
    for (auto& pad : m_Pads) {
        if (pad->IsConnected() && !pad->m_Device->IsAlive()) {
            FIRE2D_INFO("Gamepad " + std::to_string(pad->Slot()) + " disconnected: " + pad->Name());
            pad->Detach();
            Notify(*pad, false);
        }
    }
    m_Pending.erase(std::remove_if(m_Pending.begin(), m_Pending.end(),
                                   [](const auto& d) { return !d->IsAlive(); }),
                    m_Pending.end());

    // 3. Готовые - в слоты.
    for (size_t i = 0; i < m_Pending.size();) {
        if (m_Pending[i]->IsReady() && Assign(m_Pending[i])) {
            m_Pending.erase(m_Pending.begin() + i);
        } else {
            ++i;
        }
    }

    // 4. Кадр каждого геймпада; "текущий" - последний с активностью.
    for (auto& pad : m_Pads) {
        if (!pad->IsConnected()) continue;
        pad->Update(dt);
        if (pad->HadActivity()) m_Primary = pad->Slot();
    }
    if (m_Primary >= 0 && !m_Pads[m_Primary]->IsConnected()) m_Primary = -1;
    if (m_Primary < 0) {
        for (auto& pad : m_Pads)
            if (pad->IsConnected()) { m_Primary = pad->Slot(); break; }
    }
}

Gamepad* GamepadManager::Get(int slot) {
    if (slot < 0 || slot >= kMaxGamepads) return m_Empty.get();
    return m_Pads[slot].get();
}

Gamepad* GamepadManager::Primary() {
    return m_Primary >= 0 ? m_Pads[m_Primary].get() : m_Pads[0].get();
}

int GamepadManager::Count() const {
    int n = 0;
    for (auto& pad : m_Pads) n += pad->IsConnected() ? 1 : 0;
    return n;
}

int GamepadManager::AddListener(GamepadConnectionCallback cb) {
    if (!cb) return 0;
    const int id = m_NextListenerId++;
    m_Listeners.emplace_back(id, std::move(cb));
    return id;
}

void GamepadManager::RemoveListener(int id) {
    m_Listeners.erase(std::remove_if(m_Listeners.begin(), m_Listeners.end(),
                                     [id](const auto& l) { return l.first == id; }),
                      m_Listeners.end());
}

Gamepad* GamepadManager::ConnectVirtual(std::shared_ptr<IGamepadDevice> device) {
    if (!device || !device->IsAlive()) return nullptr;
    if (!device->IsReady()) {
        m_Pending.push_back(std::move(device));
        return nullptr;
    }
    return Assign(device);
}

int GamepadManager::ChooseSlot(const std::string& identity) const {
    // Тот же геймпад - в свой прежний слот (игрок 2 не становится игроком 3
    // после того, как у него сел и вернулся контроллер).
    if (!identity.empty()) {
        for (int i = 0; i < kMaxGamepads; ++i)
            if (!m_Pads[i]->IsConnected() && m_Pads[i]->m_LastIdentity == identity) return i;
    }
    // Слоты, которые ещё никто не занимал, - раньше чужих освободившихся.
    for (int i = 0; i < kMaxGamepads; ++i)
        if (!m_Pads[i]->IsConnected() && m_Pads[i]->m_LastIdentity.empty()) return i;
    for (int i = 0; i < kMaxGamepads; ++i)
        if (!m_Pads[i]->IsConnected()) return i;
    return -1;
}

Gamepad* GamepadManager::Assign(const std::shared_ptr<IGamepadDevice>& device) {
    const int slot = ChooseSlot(device->Identity());
    if (slot < 0) return nullptr;
    Gamepad& pad = *m_Pads[slot];
    pad.Attach(device);
    const GamepadInfo& info = pad.Info();
    char ids[16];
    std::snprintf(ids, sizeof ids, "%04x:%04x", info.vendorId, info.productId);
    FIRE2D_INFO("Gamepad " + std::to_string(slot) + " connected: " + info.name + " [" +
                GamepadDb::FamilyName(info.family) + " / " + GamepadDb::ModelName(info.model) + ", " +
                GamepadDb::ConnectionName(info.connection) + ", " +
                GamepadDb::BackendName(info.backend) + ", " + ids + "]");
    Notify(pad, true);
    return &pad;
}

void GamepadManager::Notify(Gamepad& pad, bool connected) {
    // Копия: слушатель может отписаться из колбэка.
    auto listeners = m_Listeners;
    for (auto& [id, cb] : listeners) cb(pad, connected);
}

} // namespace Fire2D::Input
