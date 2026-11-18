#include "Fire2D/Input/GamepadDb.h"

#include <cctype>

namespace Fire2D::Input::GamepadDb {

namespace {

using C = GamepadConnection;
using M = GamepadModel;

constexpr KnownDevice kDevices[] = {
    // --- Sony ---
    { kVendorSony, 0x0268, M::DualShock3,    C::Unknown,   "DualShock 3" },
    { kVendorSony, 0x05C4, M::DualShock4,    C::Unknown,   "DualShock 4" },
    { kVendorSony, 0x09CC, M::DualShock4,    C::Unknown,   "DualShock 4" },
    { kVendorSony, 0x0BA0, M::DualShock4,    C::Wireless,  "DualShock 4 (USB Wireless Adaptor)" },
    { kVendorSony, 0x0CE6, M::DualSense,     C::Unknown,   "DualSense Wireless Controller" },
    { kVendorSony, 0x0DF2, M::DualSenseEdge, C::Unknown,   "DualSense Edge Wireless Controller" },
    // --- Microsoft ---
    { kVendorMicrosoft, 0x028E, M::Xbox360,    C::Usb,       "Xbox 360 Controller" },
    { kVendorMicrosoft, 0x028F, M::Xbox360,    C::Wireless,  "Xbox 360 Wireless Controller" },
    { kVendorMicrosoft, 0x0719, M::Xbox360,    C::Wireless,  "Xbox 360 Wireless Controller" },
    { kVendorMicrosoft, 0x02A1, M::Xbox360,    C::Wireless,  "Xbox 360 Wireless Controller" },
    { kVendorMicrosoft, 0x02D1, M::XboxOne,    C::Usb,       "Xbox One Controller" },
    { kVendorMicrosoft, 0x02DD, M::XboxOne,    C::Usb,       "Xbox One Controller" },
    { kVendorMicrosoft, 0x02EA, M::XboxOne,    C::Usb,       "Xbox One S Controller" },
    { kVendorMicrosoft, 0x02E0, M::XboxOne,    C::Bluetooth, "Xbox One S Controller" },
    { kVendorMicrosoft, 0x02FD, M::XboxOne,    C::Bluetooth, "Xbox One S Controller" },
    { kVendorMicrosoft, 0x0B20, M::XboxOne,    C::Bluetooth, "Xbox One S Controller" },
    { kVendorMicrosoft, 0x02FF, M::XboxOne,    C::Unknown,   "Xbox One Controller" },
    { kVendorMicrosoft, 0x02E3, M::XboxElite,  C::Usb,       "Xbox Elite Controller" },
    { kVendorMicrosoft, 0x0B00, M::XboxElite,  C::Usb,       "Xbox Elite Controller Series 2" },
    { kVendorMicrosoft, 0x0B05, M::XboxElite,  C::Bluetooth, "Xbox Elite Controller Series 2" },
    { kVendorMicrosoft, 0x0B22, M::XboxElite,  C::Bluetooth, "Xbox Elite Controller Series 2" },
    { kVendorMicrosoft, 0x0B12, M::XboxSeries, C::Usb,       "Xbox Series X|S Controller" },
    { kVendorMicrosoft, 0x0B13, M::XboxSeries, C::Bluetooth, "Xbox Series X|S Controller" },
    // --- Nintendo ---
    { kVendorNintendo, 0x2009, M::SwitchPro,   C::Unknown, "Switch Pro Controller" },
    { kVendorNintendo, 0x2006, M::JoyConLeft,  C::Unknown, "Joy-Con (L)" },
    { kVendorNintendo, 0x2007, M::JoyConRight, C::Unknown, "Joy-Con (R)" },
    { kVendorNintendo, 0x200E, M::JoyConPair,  C::Usb,     "Joy-Con Charging Grip" },
};

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// 4 hex-символа -> число; false - не hex.
bool ParseHex16(std::string_view s, uint16_t& out) {
    if (s.size() < 4) return false;
    uint16_t v = 0;
    for (int i = 0; i < 4; ++i) {
        const int d = HexDigit(s[i]);
        if (d < 0) return false;
        v = uint16_t(v << 4 | d);
    }
    out = v;
    return true;
}

// Регистронезависимый поиск.
size_t FindNoCase(std::string_view hay, std::string_view needle) {
    if (needle.size() > hay.size()) return std::string_view::npos;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        size_t k = 0;
        while (k < needle.size() &&
               std::tolower((unsigned char)hay[i + k]) == std::tolower((unsigned char)needle[k])) ++k;
        if (k == needle.size()) return i;
    }
    return std::string_view::npos;
}

bool IsPlayStation5(GamepadModel m) { return m == M::DualSense || m == M::DualSenseEdge; }
bool IsModernXbox(GamepadModel m)   { return m == M::XboxOne || m == M::XboxElite || m == M::XboxSeries; }

} // namespace

const KnownDevice* Find(uint16_t vendorId, uint16_t productId) {
    for (const auto& d : kDevices)
        if (d.vendorId == vendorId && d.productId == productId) return &d;
    return nullptr;
}

GamepadFamily FamilyOf(GamepadModel model) {
    switch (model) {
        case M::Xbox360: case M::XboxOne: case M::XboxElite: case M::XboxSeries:
            return GamepadFamily::Xbox;
        case M::DualShock3: case M::DualShock4: case M::DualSense: case M::DualSenseEdge:
            return GamepadFamily::PlayStation;
        case M::SwitchPro: case M::JoyConLeft: case M::JoyConRight: case M::JoyConPair:
            return GamepadFamily::Nintendo;
        case M::Unknown: break;
    }
    return GamepadFamily::Unknown;
}

GamepadFamily FamilyFromVendor(uint16_t vendorId) {
    switch (vendorId) {
        case kVendorSony:      return GamepadFamily::PlayStation;
        case kVendorMicrosoft: return GamepadFamily::Xbox;
        case kVendorNintendo:  return GamepadFamily::Nintendo;
    }
    return GamepadFamily::Unknown;
}

const char* ModelName(GamepadModel model) {
    switch (model) {
        case M::Unknown:       return "Unknown";
        case M::Xbox360:       return "Xbox 360";
        case M::XboxOne:       return "Xbox One";
        case M::XboxElite:     return "Xbox Elite";
        case M::XboxSeries:    return "Xbox Series";
        case M::DualShock3:    return "DualShock 3";
        case M::DualShock4:    return "DualShock 4";
        case M::DualSense:     return "DualSense";
        case M::DualSenseEdge: return "DualSense Edge";
        case M::SwitchPro:     return "Switch Pro";
        case M::JoyConLeft:    return "Joy-Con (L)";
        case M::JoyConRight:   return "Joy-Con (R)";
        case M::JoyConPair:    return "Joy-Con (L+R)";
    }
    return "Unknown";
}

const char* FamilyName(GamepadFamily family) {
    switch (family) {
        case GamepadFamily::Unknown:     return "Unknown";
        case GamepadFamily::Xbox:        return "Xbox";
        case GamepadFamily::PlayStation: return "PlayStation";
        case GamepadFamily::Nintendo:    return "Nintendo";
    }
    return "Unknown";
}

const char* ConnectionName(GamepadConnection c) {
    switch (c) {
        case C::Unknown:   return "Unknown";
        case C::Usb:       return "USB";
        case C::Bluetooth: return "Bluetooth";
        case C::Wireless:  return "Wireless";
        case C::Virtual:   return "Virtual";
    }
    return "Unknown";
}

const char* BackendName(GamepadBackend b) {
    switch (b) {
        case GamepadBackend::Generic: return "Generic";
        case GamepadBackend::XInput:  return "XInput";
        case GamepadBackend::Hid:     return "HID";
        case GamepadBackend::Virtual: return "Virtual";
    }
    return "Generic";
}

uint32_t FeaturesOf(GamepadModel model) {
    using F = GamepadFeature;
    switch (model) {
        case M::DualSense:
        case M::DualSenseEdge:
            return F::Rumble | F::Light | F::PlayerLeds | F::Gyro | F::Accelerometer |
                   F::Touchpad | F::Battery | F::AdaptiveTriggers | F::MicLed;
        case M::DualShock4:
            return F::Rumble | F::Light | F::Gyro | F::Accelerometer | F::Touchpad | F::Battery;
        case M::SwitchPro:
        case M::JoyConPair:
            return F::Rumble | F::PlayerLeds | F::Gyro | F::Accelerometer | F::Battery;
        case M::JoyConLeft:
        case M::JoyConRight:
            return F::Rumble | F::PlayerLeds | F::Gyro | F::Accelerometer | F::Battery;
        case M::Xbox360: case M::XboxOne: case M::XboxElite: case M::XboxSeries:
            return F::Rumble | F::Battery;
        case M::DualShock3:
            return uint32_t(F::Rumble);
        case M::Unknown: break;
    }
    return 0;
}

void Describe(GamepadInfo& info) {
    if (const KnownDevice* d = Find(info.vendorId, info.productId)) {
        info.model  = d->model;
        info.family = FamilyOf(d->model);
        if (info.connection == C::Unknown) info.connection = d->connection;
        if (info.name.empty()) info.name = d->name;
    } else if (info.family == GamepadFamily::Unknown) {
        info.family = FamilyFromVendor(info.vendorId);
    }
}

ButtonLabel Label(GamepadFamily family, GamepadButton button) {
    using B = GamepadButton;
    using L = ButtonLabel;
    switch (family) {
        case GamepadFamily::PlayStation:
            switch (button) {
                case B::South: return L::Cross;
                case B::East:  return L::Circle;
                case B::West:  return L::Square;
                case B::North: return L::Triangle;
                default: return L::None;
            }
        case GamepadFamily::Nintendo:          // A справа, B снизу
            switch (button) {
                case B::South: return L::B;
                case B::East:  return L::A;
                case B::West:  return L::Y;
                case B::North: return L::X;
                default: return L::None;
            }
        case GamepadFamily::Xbox:
        case GamepadFamily::Unknown:
            switch (button) {
                case B::South: return L::A;
                case B::East:  return L::B;
                case B::West:  return L::X;
                case B::North: return L::Y;
                default: return L::None;
            }
    }
    return L::None;
}

const char* ButtonName(GamepadFamily family, GamepadModel model, GamepadButton button) {
    using B = GamepadButton;
    switch (button) {
        case B::South: case B::East: case B::West: case B::North:
            switch (Label(family, button)) {
                case ButtonLabel::A:        return "A";
                case ButtonLabel::B:        return "B";
                case ButtonLabel::X:        return "X";
                case ButtonLabel::Y:        return "Y";
                case ButtonLabel::Cross:    return "Cross";
                case ButtonLabel::Circle:   return "Circle";
                case ButtonLabel::Square:   return "Square";
                case ButtonLabel::Triangle: return "Triangle";
                case ButtonLabel::None:     break;
            }
            return "?";
        case B::DPadUp:    return "D-Pad Up";
        case B::DPadDown:  return "D-Pad Down";
        case B::DPadLeft:  return "D-Pad Left";
        case B::DPadRight: return "D-Pad Right";
        case B::Touchpad:  return "Touchpad";
        case B::LeftPaddle1:  return model == M::XboxElite ? "P3" : "Left Paddle";
        case B::RightPaddle1: return model == M::XboxElite ? "P1" : "Right Paddle";
        case B::LeftPaddle2:  return model == M::XboxElite ? "P4" : "Left Paddle 2";
        case B::RightPaddle2: return model == M::XboxElite ? "P2" : "Right Paddle 2";
        case B::LeftFn:    return "Left Fn";
        case B::RightFn:   return "Right Fn";
        case B::Count:     return "";
        default: break;
    }

    switch (family) {
        case GamepadFamily::PlayStation:
            switch (button) {
                case B::LeftShoulder:  return "L1";
                case B::RightShoulder: return "R1";
                case B::LeftTrigger:   return "L2";
                case B::RightTrigger:  return "R2";
                case B::LeftStick:     return "L3";
                case B::RightStick:    return "R3";
                case B::Back:          return IsPlayStation5(model) ? "Create" : "Share";
                case B::Start:         return "Options";
                case B::Guide:         return "PS";
                case B::Misc1:         return "Mute";
                default: break;
            }
            break;
        case GamepadFamily::Nintendo:
            switch (button) {
                case B::LeftShoulder:  return "L";
                case B::RightShoulder: return "R";
                case B::LeftTrigger:   return "ZL";
                case B::RightTrigger:  return "ZR";
                case B::LeftStick:     return "LS";
                case B::RightStick:    return "RS";
                case B::Back:          return "-";
                case B::Start:         return "+";
                case B::Guide:         return "Home";
                case B::Misc1:         return "Capture";
                default: break;
            }
            break;
        case GamepadFamily::Xbox:
        case GamepadFamily::Unknown:
            switch (button) {
                case B::LeftShoulder:  return "LB";
                case B::RightShoulder: return "RB";
                case B::LeftTrigger:   return "LT";
                case B::RightTrigger:  return "RT";
                case B::LeftStick:     return "LS";
                case B::RightStick:    return "RS";
                case B::Back:          return IsModernXbox(model) ? "View" : "Back";
                case B::Start:         return IsModernXbox(model) ? "Menu" : "Start";
                case B::Guide:         return family == GamepadFamily::Xbox ? "Xbox" : "Guide";
                case B::Misc1:         return model == M::XboxSeries ? "Share" : "Misc";
                default: break;
            }
            break;
    }
    return "?";
}

GamepadButton ConfirmButton(GamepadFamily family) {
    return family == GamepadFamily::Nintendo ? GamepadButton::East : GamepadButton::South;
}

GamepadButton CancelButton(GamepadFamily family) {
    return family == GamepadFamily::Nintendo ? GamepadButton::South : GamepadButton::East;
}

const char* ButtonId(GamepadButton button) {
    using B = GamepadButton;
    switch (button) {
        case B::South: return "South";
        case B::East: return "East";
        case B::West: return "West";
        case B::North: return "North";
        case B::LeftShoulder: return "LeftShoulder";
        case B::RightShoulder: return "RightShoulder";
        case B::LeftTrigger: return "LeftTrigger";
        case B::RightTrigger: return "RightTrigger";
        case B::LeftStick: return "LeftStick";
        case B::RightStick: return "RightStick";
        case B::Back: return "Back";
        case B::Start: return "Start";
        case B::Guide: return "Guide";
        case B::DPadUp: return "DPadUp";
        case B::DPadDown: return "DPadDown";
        case B::DPadLeft: return "DPadLeft";
        case B::DPadRight: return "DPadRight";
        case B::Touchpad: return "Touchpad";
        case B::Misc1: return "Misc1";
        case B::LeftPaddle1: return "LeftPaddle1";
        case B::RightPaddle1: return "RightPaddle1";
        case B::LeftPaddle2: return "LeftPaddle2";
        case B::RightPaddle2: return "RightPaddle2";
        case B::LeftFn: return "LeftFn";
        case B::RightFn: return "RightFn";
        case B::Count: break;
    }
    return "";
}

uint8_t PlayerLedPattern(GamepadModel model, int index) {
    if (index < 0) return 0;
    switch (model) {
        case M::DualSense:
        case M::DualSenseEdge: {
            // 5 светодиодов под тачпадом, рисунок как у PS5 (центр, два, три...).
            static constexpr uint8_t kPs5[5] = { 0x04, 0x0A, 0x15, 0x1B, 0x1F };
            return kPs5[index % 5];
        }
        case M::SwitchPro: case M::JoyConLeft: case M::JoyConRight: case M::JoyConPair: {
            // 4 светодиода, рисунок как у Switch (1..4 - "столбик", 5..8 - комбинации).
            static constexpr uint8_t kSwitch[8] = { 0x1, 0x3, 0x7, 0xF, 0x9, 0x5, 0xD, 0x6 };
            return kSwitch[index % 8];
        }
        default: break;
    }
    return 0;
}

void PlayerLightColor(int index, uint8_t& r, uint8_t& g, uint8_t& b) {
    static constexpr uint8_t kColors[4][3] = {
        { 0x00, 0x00, 0x40 },   // синий
        { 0x40, 0x00, 0x00 },   // красный
        { 0x00, 0x40, 0x00 },   // зелёный
        { 0x20, 0x00, 0x20 },   // розовый
    };
    const auto& c = kColors[(index < 0 ? 0 : index) % 4];
    r = c[0]; g = c[1]; b = c[2];
}

bool ParseGlfwGuid(std::string_view guid, uint16_t& vendorId, uint16_t& productId) {
    if (guid.size() < 20 || IsXInputGuid(guid)) return false;
    uint16_t v = 0, p = 0;
    if (!ParseHex16(guid.substr(8, 4), v) || !ParseHex16(guid.substr(16, 4), p)) return false;
    // Little-endian: "4c05" -> 0x054C.
    v = uint16_t((v >> 8) | (v << 8));
    p = uint16_t((p >> 8) | (p << 8));
    if (v == 0) return false;
    vendorId = v;
    productId = p;
    return true;
}

bool IsXInputGuid(std::string_view guid) {
    return guid.size() >= 12 && guid.substr(0, 12) == "78696e707574";
}

bool ParseVidPidFromName(std::string_view name, uint16_t& vendorId, uint16_t& productId) {
    // Chrome: "... (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)".
    const size_t vPos = FindNoCase(name, "vendor: ");
    const size_t pPos = FindNoCase(name, "product: ");
    if (vPos != std::string_view::npos && pPos != std::string_view::npos) {
        uint16_t v = 0, p = 0;
        if (ParseHex16(name.substr(vPos + 8), v) && ParseHex16(name.substr(pPos + 9), p)) {
            vendorId = v; productId = p;
            return true;
        }
    }
    // Firefox: "054c-0ce6-DualSense Wireless Controller".
    if (name.size() >= 10 && name[4] == '-' && name[9] == '-') {
        uint16_t v = 0, p = 0;
        if (ParseHex16(name.substr(0, 4), v) && ParseHex16(name.substr(5, 4), p)) {
            vendorId = v; productId = p;
            return true;
        }
    }
    return false;
}

} // namespace Fire2D::Input::GamepadDb
