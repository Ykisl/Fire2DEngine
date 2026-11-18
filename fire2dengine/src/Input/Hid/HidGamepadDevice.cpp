#include "HidGamepadDevice.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>

namespace Fire2D::Input::Hid {

namespace {
constexpr int   kReadTimeoutMs     = 50;     // шаг проверки m_Stop и отложенного вывода
constexpr float kMaxSampleDt       = 0.05f;  // разрыв в репортах больше - не интегрировать
constexpr auto  kMinWriteInterval  = std::chrono::milliseconds(4);
}

HidGamepadDevice::HidGamepadDevice(DeviceInfo hid, std::unique_ptr<GamepadDriver> driver)
    : m_Hid(std::move(hid)), m_Driver(std::move(driver)) {
    m_PreInfo.backend    = GamepadBackend::Hid;
    m_PreInfo.vendorId   = m_Hid.vendorId;
    m_PreInfo.productId  = m_Hid.productId;
    m_PreInfo.connection = m_Hid.bus;
    m_Identity = m_Hid.path;
}

HidGamepadDevice::~HidGamepadDevice() {
    RequestStop();
    if (m_Thread.joinable()) m_Thread.join();
}

void HidGamepadDevice::Start() {
    m_Thread = std::thread([this] { ThreadMain(); });
}

void HidGamepadDevice::RequestStop() {
    m_Stop.store(true, std::memory_order_release);
}

const GamepadInfo& HidGamepadDevice::Info() const {
    return IsReady() ? m_Info : m_PreInfo;
}

std::string HidGamepadDevice::Identity() const {
    return IsReady() ? m_Identity : m_Hid.path;
}

void HidGamepadDevice::Snapshot(GamepadFrame& out) {
    std::lock_guard lock(m_Mutex);
    out.state    = m_State;
    out.pressed  = m_PressedLatch;
    out.released = m_ReleasedLatch;
    m_PressedLatch = m_ReleasedLatch = 0;
    out.hasGyroDelta = IsReady() && m_Info.Has(GamepadFeature::Gyro);
    out.gyroDelta = m_GyroAccum;
    m_GyroAccum = {};
}

void HidGamepadDevice::SetOutput(const GamepadOutput& out) {
    std::lock_guard lock(m_Mutex);
    if (m_Output == out && !m_OutputDirty) return;
    m_Output = out;
    m_OutputDirty = true;
}

bool HidGamepadDevice::LastRawReport(std::vector<uint8_t>& out) const {
    std::lock_guard lock(m_Mutex);
    out = m_RawReport;
    return !out.empty();
}

GamepadDeviceStats HidGamepadDevice::Stats() const {
    std::lock_guard lock(m_Mutex);
    return { m_ReportRate, m_BadReports, m_OutputReports, m_OutputErrors };
}

void HidGamepadDevice::FlushOutput(Device& dev, bool force) {
    const auto now = Clock::now();
    if (!force && now - m_LastWrite < kMinWriteInterval) return;
    GamepadOutput out;
    {
        std::lock_guard lock(m_Mutex);
        if (!m_OutputDirty) return;
        out = m_Output;
        m_OutputDirty = false;
    }
    uint8_t report[256];
    const size_t n = m_Driver->BuildOutput(out, report, sizeof report);
    if (n > 0 && dev.CanWrite()) {
        const bool ok = dev.Write(report, n);
        std::lock_guard lock(m_Mutex);
        ++m_OutputReports;
        if (!ok && m_OutputErrors++ == 0)
            FIRE2D_WARN("Gamepad HID: output report rejected by " + m_Info.name +
                        " (rumble / lights / triggers may not work)");
    }
    m_LastWrite = now;
}

void HidGamepadDevice::ThreadMain() {
    std::unique_ptr<Device> dev = Open(m_Hid);
    if (!dev) {
        FIRE2D_WARN("Gamepad HID: cannot open " + m_Hid.path + " (busy in another program?)");
        m_Dead.store(true, std::memory_order_release);
        return;
    }

    GamepadInfo info = m_PreInfo;
    std::string identity = m_Hid.path;
    if (!m_Driver->Init(*dev, m_Hid, info, identity)) {
        FIRE2D_WARN("Gamepad HID: driver init failed for " + m_Hid.path);
        m_Dead.store(true, std::memory_order_release);
        return;
    }
    if (!dev->CanWrite())
        FIRE2D_WARN("Gamepad HID: " + info.name + " opened read-only - rumble and lights unavailable");
    m_Info = std::move(info);
    m_Identity = std::move(identity);
    m_Ready.store(true, std::memory_order_release);

    std::vector<uint8_t> buf(std::max<size_t>(m_Hid.inputReportSize, 64));
    bool haveLast = false;
    while (!m_Stop.load(std::memory_order_acquire)) {
        const int n = dev->Read(buf.data(), buf.size(), kReadTimeoutMs);
        if (n < 0) {
            m_Dead.store(true, std::memory_order_release);
            break;
        }
        if (n > 0) {
            const auto now = Clock::now();
            std::lock_guard lock(m_Mutex);
            GamepadState st = m_State;
            if (m_Driver->ParseInput(buf.data(), size_t(n), st)) {
                const uint32_t changed = st.buttons ^ m_State.buttons;
                m_PressedLatch  |= changed & st.buttons;
                m_ReleasedLatch |= changed & m_State.buttons;
                if (haveLast) {
                    const float dt = std::chrono::duration<float>(now - m_LastReport).count();
                    if (dt > 0.0f && dt < kMaxSampleDt) m_GyroAccum = m_GyroAccum + st.gyro * dt;
                }
                haveLast = true;
                m_LastReport = now;
                m_State = st;
                m_RawReport.assign(buf.begin(), buf.begin() + n);

                ++m_ReportCount;
                const float window = std::chrono::duration<float>(now - m_RateWindow).count();
                if (window >= 1.0f) {
                    m_ReportRate  = m_ReportCount / window;
                    m_ReportCount = 0;
                    m_RateWindow  = now;
                }
            }
            m_BadReports = m_Driver->BadReports();
        }
        FlushOutput(*dev, false);
    }
    // Последний вывод (сброс вибрации и триггеров при выходе) - без ограничения частоты.
    FlushOutput(*dev, true);
}

} // namespace Fire2D::Input::Hid
