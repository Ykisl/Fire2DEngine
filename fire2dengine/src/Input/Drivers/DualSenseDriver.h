#pragma once

// HID-драйвер DualSense / DualSense Edge (USB и Bluetooth). Протокол - чистые
// функции DualSenseProtocol; здесь только инициализация устройства и состояние
// соединения (тип связи, калибровка, версия прошивки, CRC-статистика).

#include "Fire2D/Input/Drivers/DualSenseProtocol.h"
#include "../Hid/HidGamepadDevice.h"

namespace Fire2D::Input {

class DualSenseDriver final : public Hid::GamepadDriver {
public:
    bool     Init(Hid::Device& dev, const Hid::DeviceInfo& hid, GamepadInfo& info, std::string& identity) override;
    bool     ParseInput(const uint8_t* data, size_t size, GamepadState& state) override;
    size_t   BuildOutput(const GamepadOutput& out, uint8_t* report, size_t capacity) override;
    uint32_t BadReports() const override { return m_BadCrc; }

    static bool Supports(uint16_t vendorId, uint16_t productId);

private:
    bool                           m_Bluetooth   = false;
    bool                           m_VibrationV2 = true;
    DualSenseProtocol::Calibration m_Calibration;
    bool                           m_SawGoodCrc = false;
    uint32_t                       m_BadCrc     = 0;
};

} // namespace Fire2D::Input
