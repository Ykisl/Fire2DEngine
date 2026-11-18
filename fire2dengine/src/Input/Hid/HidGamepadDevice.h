#pragma once

// Геймпад на своём HID-драйвере. Поток устройства: открыть -> Init драйвера
// (калибровка, режим репортов) -> цикл чтения на частоте контроллера. Каждый
// репорт обновляет состояние и защёлки нажатий (короткое нажатие между кадрами
// не теряется), интегрирует гироскоп. Выход (вибрация, LED, триггеры) пишется
// из этого же потока при изменении - главный поток не ждёт Bluetooth.

#include "Fire2D/Input/GamepadDevice.h"
#include "HidTransport.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Fire2D::Input::Hid {

// Протокол конкретной модели. Вызывается только из потока устройства.
class GamepadDriver {
public:
    virtual ~GamepadDriver() = default;
    // Сразу после открытия: режим репортов, калибровка, описание. info уже
    // содержит vendorId/productId/connection из перечисления. false - не наше устройство.
    virtual bool Init(Device& dev, const DeviceInfo& hid, GamepadInfo& info, std::string& identity) = 0;
    // Входной репорт целиком. false - не репорт состояния (игнорируется).
    virtual bool ParseInput(const uint8_t* data, size_t size, GamepadState& state) = 0;
    // Выходной репорт по желаемому состоянию; 0 - нечего слать.
    virtual size_t BuildOutput(const GamepadOutput& out, uint8_t* report, size_t capacity) = 0;
    // Отброшенные репорты (CRC и т.п.) - для статистики.
    virtual uint32_t BadReports() const { return 0; }
};

class HidGamepadDevice final : public IGamepadDevice {
public:
    HidGamepadDevice(DeviceInfo hid, std::unique_ptr<GamepadDriver> driver);
    ~HidGamepadDevice() override;

    void Start();
    // Попросить поток завершиться (без ожидания): остановка нескольких устройств
    // параллельно, деструктор потом только join'ит.
    void RequestStop();
    const DeviceInfo& Hid() const { return m_Hid; }

    const GamepadInfo& Info() const override;
    std::string Identity() const override;
    bool IsReady() const override { return m_Ready.load(std::memory_order_acquire); }
    bool IsAlive() const override { return !m_Dead.load(std::memory_order_acquire); }
    void Snapshot(GamepadFrame& out) override;
    void SetOutput(const GamepadOutput& out) override;
    bool LastRawReport(std::vector<uint8_t>& out) const override;
    GamepadDeviceStats Stats() const override;

private:
    using Clock = std::chrono::steady_clock;

    void ThreadMain();
    // force - мимо ограничения частоты записи (последний вывод при остановке).
    void FlushOutput(Device& dev, bool force);

    DeviceInfo                     m_Hid;
    std::unique_ptr<GamepadDriver> m_Driver;       // только поток устройства
    GamepadInfo                    m_PreInfo;      // VID/PID/backend - с конструктора
    GamepadInfo                    m_Info;         // полное - пишется потоком ДО m_Ready
    std::string                    m_Identity;     // то же

    std::thread       m_Thread;
    std::atomic<bool> m_Stop{ false }, m_Ready{ false }, m_Dead{ false };
    Clock::time_point m_LastWrite{};               // только поток устройства

    mutable std::mutex m_Mutex;                    // всё ниже
    GamepadState  m_State;
    uint32_t      m_PressedLatch = 0, m_ReleasedLatch = 0;
    Math::Vec3    m_GyroAccum{};
    Clock::time_point m_LastReport{};
    GamepadOutput m_Output;
    bool          m_OutputDirty = false;
    std::vector<uint8_t> m_RawReport;
    uint32_t      m_ReportCount = 0;
    float         m_ReportRate = 0.0f;
    uint32_t      m_BadReports = 0;
    uint32_t      m_OutputReports = 0, m_OutputErrors = 0;
    Clock::time_point m_RateWindow{};
};

} // namespace Fire2D::Input::Hid
