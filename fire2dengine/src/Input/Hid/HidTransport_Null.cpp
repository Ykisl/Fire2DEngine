// HID-транспорт для платформ без своей реализации: устройств нет, геймпады
// приходят только через GLFW (Linux hidraw / macOS IOKit - следующие этапы).

#include "HidTransport.h"

namespace Fire2D::Input::Hid {

bool IsAvailable() { return false; }

std::vector<DeviceInfo> Enumerate(const std::function<bool(uint16_t, uint16_t)>&) { return {}; }

std::unique_ptr<Device> Open(const DeviceInfo&) { return nullptr; }

HotplugWatch::HotplugWatch() = default;
HotplugWatch::~HotplugWatch() = default;
bool HotplugWatch::Start(std::atomic<bool>*) { return false; }
void HotplugWatch::Stop() {}

} // namespace Fire2D::Input::Hid
