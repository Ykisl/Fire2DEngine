// Бэкенд своих HID-драйверов: перечисляет известные геймпады (по уведомлениям
// ОС о подключении), создаёт HidGamepadDevice с драйвером модели.

#include "../GamepadBackend.h"
#include "../Drivers/DualSenseDriver.h"
#include "HidGamepadDevice.h"
#include "HidTransport.h"

#include <map>
#include <set>

namespace Fire2D::Input {

namespace {

std::unique_ptr<Hid::GamepadDriver> CreateDriver(uint16_t vid, uint16_t pid) {
    if (DualSenseDriver::Supports(vid, pid)) return std::make_unique<DualSenseDriver>();
    return nullptr;
}

bool HasDriver(uint16_t vid, uint16_t pid) {
    return DualSenseDriver::Supports(vid, pid);
}

class HidGamepadBackend final : public IGamepadBackend {
public:
    HidGamepadBackend() {
        // Без уведомлений - только стартовое перечисление (m_Changed = true).
        m_Watch.Start(&m_Changed);
    }
    ~HidGamepadBackend() override { Shutdown(); }

    const char* Name() const override { return "HID"; }

    void Update(std::vector<std::shared_ptr<IGamepadDevice>>& added, const GamepadClaims&) override {
        if (!m_Changed.exchange(false)) return;
        const auto list = Hid::Enumerate(HasDriver);

        // Устройство пропало из системы - забыть (переподключение создаст новое).
        // Умершее, но ещё перечисляемое, не пересоздаём: иначе занятое другой
        // программой устройство открывалось бы на каждом уведомлении.
        std::set<std::string> present;
        for (const auto& d : list) present.insert(d.path);
        for (auto it = m_Devices.begin(); it != m_Devices.end();) {
            if (!present.count(it->first)) {
                it->second->RequestStop();
                it = m_Devices.erase(it);
            } else {
                ++it;
            }
        }

        for (const auto& d : list) {
            if (m_Devices.count(d.path)) continue;
            auto driver = CreateDriver(d.vendorId, d.productId);
            if (!driver) continue;
            auto device = std::make_shared<Hid::HidGamepadDevice>(d, std::move(driver));
            device->Start();
            m_Devices[d.path] = device;
            added.push_back(device);
        }
    }

    void Shutdown() override {
        m_Watch.Stop();
        for (auto& [path, device] : m_Devices) device->RequestStop();   // все разом,
        m_Devices.clear();                                               // потом join
    }

private:
    Hid::HotplugWatch m_Watch;
    std::atomic<bool> m_Changed{ true };
    std::map<std::string, std::shared_ptr<Hid::HidGamepadDevice>> m_Devices;
};

} // namespace

std::unique_ptr<IGamepadBackend> CreateHidGamepadBackend() {
    if (!Hid::IsAvailable()) return nullptr;
    return std::make_unique<HidGamepadBackend>();
}

} // namespace Fire2D::Input
