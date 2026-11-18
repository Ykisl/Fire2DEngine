#include "DualSenseDriver.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/GamepadDb.h"

#include <cstdio>
#include <cstring>

namespace Fire2D::Input {

namespace DS = DualSenseProtocol;

bool DualSenseDriver::Supports(uint16_t vendorId, uint16_t productId) {
    return vendorId == GamepadDb::kVendorSony &&
           (productId == DS::kProductDualSense || productId == DS::kProductDualSenseEdge);
}

bool DualSenseDriver::Init(Hid::Device& dev, const Hid::DeviceInfo& hid, GamepadInfo& info, std::string& identity) {
    // Тип связи: путь интерфейса (BT HID GUID), иначе - по длине входного репорта (USB 64, BT 78).
    m_Bluetooth = hid.bus == GamepadConnection::Bluetooth ||
                  (hid.bus == GamepadConnection::Unknown && hid.inputReportSize >= DS::kInputBtSize);
    info.connection = m_Bluetooth ? GamepadConnection::Bluetooth : GamepadConnection::Usb;
    GamepadDb::Describe(info);
    info.features = GamepadDb::FeaturesOf(info.model);

    uint8_t buf[64];

    // Калибровка. По Bluetooth чтение этого feature-репорта заодно переключает
    // контроллер в расширенный режим (репорт 0x31: гироскоп, тачпад, батарея).
    // Первое обращение по BT иногда не проходит - несколько попыток.
    bool calibrated = false;
    for (int attempt = 0; attempt < 3 && !calibrated; ++attempt) {
        std::memset(buf, 0, sizeof buf);
        buf[0] = DS::kFeatureCalibration;
        const int n = dev.GetFeature(buf, DS::kCalibrationSize);
        if (n >= 35) {
            m_Calibration = DS::ParseCalibration(buf, size_t(n));
            calibrated = true;
        }
    }

    std::memset(buf, 0, sizeof buf);
    buf[0] = DS::kFeatureFirmware;
    int n = dev.GetFeature(buf, DS::kFirmwareSize);
    const uint16_t firmware = n > 0 ? DS::ParseFirmwareUpdateVersion(buf, size_t(n)) : 0;
    // Неизвестная версия - считаем свежей (2.21+ вышла в 2021-м).
    m_VibrationV2 = firmware == 0 || firmware >= DS::kFirmwareVibrationV2;

    // MAC - устойчивая личность: тот же контроллер по USB и по BT - один слот.
    std::memset(buf, 0, sizeof buf);
    buf[0] = DS::kFeaturePairing;
    n = dev.GetFeature(buf, DS::kPairingSize);
    char mac[18];
    if (n > 0 && DS::ParsePairingMac(buf, size_t(n), mac)) identity = std::string("dualsense/") + mac;

    // Сбросить стартовую анимацию лайтбара (BT), иначе он не примет цвет.
    if (dev.CanWrite()) {
        uint8_t common[DS::kCommonSize];
        uint8_t report[DS::kOutputBtSize];
        DS::BuildLightbarReset(common);
        const size_t len = DS::WrapOutputReport(common, m_Bluetooth, report, sizeof report);
        if (len) dev.Write(report, len);
    }

    char line[160];
    std::snprintf(line, sizeof line, "%s: %s, firmware %04x, calibration %s, vibration %s",
                  info.name.c_str(), m_Bluetooth ? "Bluetooth" : "USB", firmware,
                  !calibrated ? "not read (defaults)" : m_Calibration.valid ? "ok" : "invalid (defaults)",
                  m_VibrationV2 ? "v2" : "compat");
    FIRE2D_INFO(line);
    return true;
}

bool DualSenseDriver::ParseInput(const uint8_t* data, size_t size, GamepadState& state) {
    GamepadState next = state;
    bool crcOk = true;
    if (!DS::ParseInputReport(data, size, m_Bluetooth, m_Calibration, next, &crcOk)) return false;
    if (data[0] == DS::kReportInputBt) {
        if (crcOk) {
            m_SawGoodCrc = true;
        } else {
            ++m_BadCrc;
            // Пока не было ни одного верного CRC, не отбрасываем: ошибка была бы
            // в нашем понимании протокола, а не в данных.
            if (m_SawGoodCrc) return false;
        }
    }
    state = next;
    return true;
}

size_t DualSenseDriver::BuildOutput(const GamepadOutput& out, uint8_t* report, size_t capacity) {
    uint8_t common[DS::kCommonSize];
    DS::BuildCommon(out, m_VibrationV2, common);
    return DS::WrapOutputReport(common, m_Bluetooth, report, capacity);
}

} // namespace Fire2D::Input
