// HID-транспорт Windows: SetupAPI (перечисление), hid.dll (атрибуты, caps,
// feature), overlapped ReadFile/WriteFile, CM_Register_Notification (hot-plug).

#include "HidTransport.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace Fire2D::Input::Hid {

namespace {

std::string ToUtf8(const wchar_t* w) {
    if (!w || !*w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(n > 0 ? n - 1 : 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

bool Hex(std::string_view s, size_t digits, uint16_t& out) {
    if (s.size() < digits) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < digits; ++i) {
        const char c = s[i];
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else return false;
        v = v << 4 | uint32_t(d);
    }
    out = uint16_t(v);   // для "vid&0002054c" берутся младшие 16 бит
    return true;
}

// VID/PID из пути интерфейса без открытия устройства:
//   USB:       \\?\hid#vid_054c&pid_0ce6&mi_03#...
//   Bluetooth: \\?\hid#{00001124-...}_vid&0002054c_pid&0ce6#...
bool ParsePathIds(std::string lower, uint16_t& vid, uint16_t& pid) {
    size_t v = lower.find("vid_");
    bool ok = false;
    if (v != std::string::npos) ok = Hex(std::string_view(lower).substr(v + 4), 4, vid);
    else if ((v = lower.find("vid&")) != std::string::npos) ok = Hex(std::string_view(lower).substr(v + 4), 8, vid);
    if (!ok) return false;
    size_t p = lower.find("pid_");
    if (p == std::string::npos) p = lower.find("pid&");
    return p != std::string::npos && Hex(std::string_view(lower).substr(p + 4), 4, pid);
}

GamepadConnection BusFromPath(const std::string& lower) {
    if (lower.find("{00001124-0000-1000-8000-00805f9b34fb}") != std::string::npos ||   // BT classic HID
        lower.find("{00001812-0000-1000-8000-00805f9b34fb}") != std::string::npos)     // BLE HID over GATT
        return GamepadConnection::Bluetooth;
    if (lower.find("vid_") != std::string::npos) return GamepadConnection::Usb;
    return GamepadConnection::Unknown;
}

class Win32Device final : public Device {
public:
    Win32Device(HANDLE h, bool canWrite, const DeviceInfo& info)
        : m_Handle(h), m_CanWrite(canWrite),
          m_OutputSize(info.outputReportSize), m_FeatureSize(info.featureReportSize) {
        m_ReadEvent  = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_WriteEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_ReadBuf.resize(std::max<size_t>(info.inputReportSize, 64));
    }

    ~Win32Device() override {
        if (m_ReadPending) {
            CancelIoEx(m_Handle, &m_ReadOv);
            DWORD n = 0;
            GetOverlappedResult(m_Handle, &m_ReadOv, &n, TRUE);   // буфер чтения жив до конца отмены
        }
        CloseHandle(m_Handle);
        if (m_ReadEvent)  CloseHandle(m_ReadEvent);
        if (m_WriteEvent) CloseHandle(m_WriteEvent);
    }

    int Read(uint8_t* data, size_t capacity, int timeoutMs) override {
        if (!m_ReadPending) {
            ResetEvent(m_ReadEvent);
            std::memset(&m_ReadOv, 0, sizeof m_ReadOv);
            m_ReadOv.hEvent = m_ReadEvent;
            DWORD n = 0;
            if (ReadFile(m_Handle, m_ReadBuf.data(), DWORD(m_ReadBuf.size()), &n, &m_ReadOv))
                return Deliver(n, data, capacity);
            if (GetLastError() != ERROR_IO_PENDING) return -1;
            m_ReadPending = true;
        }
        const DWORD w = WaitForSingleObject(m_ReadEvent, DWORD(timeoutMs));
        if (w == WAIT_TIMEOUT) return 0;
        if (w != WAIT_OBJECT_0) return -1;
        DWORD n = 0;
        const BOOL ok = GetOverlappedResult(m_Handle, &m_ReadOv, &n, FALSE);
        m_ReadPending = false;
        if (!ok) return GetLastError() == ERROR_OPERATION_ABORTED ? 0 : -1;
        return Deliver(n, data, capacity);
    }

    bool Write(const uint8_t* data, size_t size) override {
        if (!m_CanWrite) return false;
        // Windows ждёт буфер длиной с самый длинный выходной репорт устройства.
        m_WriteBuf.assign(std::max<size_t>(size, m_OutputSize), 0);
        std::memcpy(m_WriteBuf.data(), data, size);
        OVERLAPPED ov{};
        ov.hEvent = m_WriteEvent;
        ResetEvent(m_WriteEvent);
        DWORD n = 0;
        if (WriteFile(m_Handle, m_WriteBuf.data(), DWORD(m_WriteBuf.size()), &n, &ov)) return true;
        if (GetLastError() != ERROR_IO_PENDING) {
            // Часть стеков не принимает WriteFile для output-репортов - через IOCTL.
            return HidD_SetOutputReport(m_Handle, m_WriteBuf.data(), ULONG(m_WriteBuf.size())) != FALSE;
        }
        if (WaitForSingleObject(m_WriteEvent, 500) != WAIT_OBJECT_0) {
            CancelIoEx(m_Handle, &ov);
            GetOverlappedResult(m_Handle, &ov, &n, TRUE);
            return false;
        }
        return GetOverlappedResult(m_Handle, &ov, &n, FALSE) != FALSE;
    }

    int GetFeature(uint8_t* data, size_t capacity) override {
        if (capacity == 0) return -1;
        std::vector<uint8_t> buf(std::max<size_t>(capacity, m_FeatureSize), 0);
        buf[0] = data[0];
        if (!HidD_GetFeature(m_Handle, buf.data(), ULONG(buf.size()))) return -1;
        const size_t n = std::min(capacity, buf.size());
        std::memcpy(data, buf.data(), n);
        return int(n);
    }

    void CancelRead() override { CancelIoEx(m_Handle, nullptr); }
    bool CanWrite() const override { return m_CanWrite; }

private:
    int Deliver(DWORD n, uint8_t* data, size_t capacity) {
        const size_t c = std::min<size_t>(n, capacity);
        std::memcpy(data, m_ReadBuf.data(), c);
        return int(c);
    }

    HANDLE     m_Handle;
    bool       m_CanWrite;
    size_t     m_OutputSize, m_FeatureSize;
    HANDLE     m_ReadEvent = nullptr, m_WriteEvent = nullptr;
    OVERLAPPED m_ReadOv{};
    bool       m_ReadPending = false;
    std::vector<uint8_t> m_ReadBuf, m_WriteBuf;
};

DWORD CALLBACK HotplugCallback(HCMNOTIFICATION, PVOID context, CM_NOTIFY_ACTION action,
                               PCM_NOTIFY_EVENT_DATA, DWORD) {
    if (action == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL ||
        action == CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL)
        static_cast<std::atomic<bool>*>(context)->store(true);
    return ERROR_SUCCESS;
}

} // namespace

bool IsAvailable() { return true; }

std::vector<DeviceInfo> Enumerate(const std::function<bool(uint16_t, uint16_t)>& filter) {
    std::vector<DeviceInfo> out;
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO set = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return out;

    std::vector<uint8_t> detailBuf;
    for (DWORD i = 0;; ++i) {
        SP_DEVICE_INTERFACE_DATA ifd{};
        ifd.cbSize = sizeof ifd;
        if (!SetupDiEnumDeviceInterfaces(set, nullptr, &hidGuid, i, &ifd)) break;

        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr);
        if (need == 0) continue;
        detailBuf.assign(need, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, need, nullptr, nullptr)) continue;

        DeviceInfo info;
        info.path = ToUtf8(detail->DevicePath);
        std::string lower = info.path;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        // Фильтр до открытия: чужие устройства (клавиатуры, мыши) не трогаем.
        uint16_t vid = 0, pid = 0;
        if (ParsePathIds(lower, vid, pid) && !filter(vid, pid)) continue;
        info.bus = BusFromPath(lower);

        // Доступ 0 - только атрибуты/caps: открывается даже занятое устройство.
        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES attr{};
        attr.Size = sizeof attr;
        if (HidD_GetAttributes(h, &attr)) {
            info.vendorId  = attr.VendorID;
            info.productId = attr.ProductID;
            info.version   = attr.VersionNumber;
        }
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps{};
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS) {
                info.usagePage         = caps.UsagePage;
                info.usage             = caps.Usage;
                info.inputReportSize   = caps.InputReportByteLength;
                info.outputReportSize  = caps.OutputReportByteLength;
                info.featureReportSize = caps.FeatureReportByteLength;
            }
            HidD_FreePreparsedData(pp);
        }
        CloseHandle(h);

        if (!filter(info.vendorId, info.productId)) continue;
        // Только коллекция геймпада/джойстика (у составных устройств бывают и другие).
        if (info.usagePage != 0x01 || (info.usage != 0x04 && info.usage != 0x05)) continue;
        out.push_back(std::move(info));
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

std::unique_ptr<Device> Open(const DeviceInfo& info) {
    const std::wstring path = ToWide(info.path);
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    bool canWrite = true;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, share, nullptr,
                           OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        canWrite = false;   // без записи: ввод работает, вибрация/LED - нет
        h = CreateFileW(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    }
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    HidD_SetNumInputBuffers(h, 64);
    return std::make_unique<Win32Device>(h, canWrite, info);
}

HotplugWatch::HotplugWatch() = default;
HotplugWatch::~HotplugWatch() { Stop(); }

bool HotplugWatch::Start(std::atomic<bool>* changed) {
    Stop();
    CM_NOTIFY_FILTER filter{};
    filter.cbSize = sizeof filter;
    filter.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    HidD_GetHidGuid(&filter.u.DeviceInterface.ClassGuid);
    HCMNOTIFICATION handle = nullptr;
    if (CM_Register_Notification(&filter, changed, HotplugCallback, &handle) != CR_SUCCESS) return false;
    m_Handle = handle;
    return true;
}

void HotplugWatch::Stop() {
    // CM_Unregister_Notification ждёт завершения колбэков.
    if (m_Handle) CM_Unregister_Notification(static_cast<HCMNOTIFICATION>(m_Handle));
    m_Handle = nullptr;
}

} // namespace Fire2D::Input::Hid
