#pragma once

// HID-транспорт: перечисление устройств, открытие, чтение/запись репортов,
// feature-репорты, уведомления о подключении. Реализация на ОС - свой файл
// (HidTransport_Win32.cpp; прочие платформы - HidTransport_Null.cpp, Linux
// hidraw / macOS IOKit - следующие этапы). Протоколы геймпадов - над этим
// слоем и от ОС не зависят.

#include "Fire2D/Input/GamepadTypes.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Fire2D::Input::Hid {

struct DeviceInfo {
    std::string       path;                 // идентификатор ОС для Open
    uint16_t          vendorId  = 0;
    uint16_t          productId = 0;
    uint16_t          version   = 0;
    uint16_t          usagePage = 0;
    uint16_t          usage     = 0;
    uint16_t          inputReportSize   = 0;   // с байтом report id
    uint16_t          outputReportSize  = 0;
    uint16_t          featureReportSize = 0;
    GamepadConnection bus = GamepadConnection::Unknown;
    std::string       product;              // UTF-8
    std::string       serial;
};

// Есть ли реализация на этой платформе.
bool IsAvailable();

// Только устройства, для которых filter(vid, pid) == true (остальные даже не открываются).
std::vector<DeviceInfo> Enumerate(const std::function<bool(uint16_t, uint16_t)>& filter);

class Device {
public:
    virtual ~Device() = default;
    // > 0 - прочитано байт (data[0] = report id), 0 - таймаут/отмена, < 0 - устройство пропало.
    virtual int  Read(uint8_t* data, size_t capacity, int timeoutMs) = 0;
    virtual bool Write(const uint8_t* data, size_t size) = 0;
    // data[0] = report id. Возвращает число байт или -1.
    virtual int  GetFeature(uint8_t* data, size_t capacity) = 0;
    // Прервать ожидающий Read из другого потока.
    virtual void CancelRead() = 0;
    virtual bool CanWrite() const = 0;
};

std::unique_ptr<Device> Open(const DeviceInfo& info);

// Уведомления о появлении/исчезновении HID-интерфейсов: changed ставится в
// true из потока ОС. false - ОС не умеет (тогда только стартовое перечисление).
class HotplugWatch {
public:
    HotplugWatch();
    ~HotplugWatch();
    bool Start(std::atomic<bool>* changed);
    void Stop();
private:
    void* m_Handle = nullptr;
};

} // namespace Fire2D::Input::Hid
