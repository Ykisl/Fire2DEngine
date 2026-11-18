#pragma once

// База известных геймпадов: VID/PID -> семейство, модель, имя; подписи кнопок
// по семейству/модели; рисунки индикатора игрока; разбор GUID'ов GLFW.
// Чистые функции без состояния - их же используют бэкенды и тесты.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/GamepadTypes.h"

#include <cstdint>
#include <string_view>

namespace Fire2D::Input::GamepadDb {

inline constexpr uint16_t kVendorSony      = 0x054C;
inline constexpr uint16_t kVendorMicrosoft = 0x045E;
inline constexpr uint16_t kVendorNintendo  = 0x057E;

struct KnownDevice {
    uint16_t          vendorId;
    uint16_t          productId;
    GamepadModel      model;
    GamepadConnection connection;   // Unknown - не следует из PID
    const char*       name;
};

// nullptr - VID/PID не в базе.
FIRE2D_EXPORT const KnownDevice* Find(uint16_t vendorId, uint16_t productId);

FIRE2D_EXPORT GamepadFamily FamilyOf(GamepadModel model);
FIRE2D_EXPORT GamepadFamily FamilyFromVendor(uint16_t vendorId);
FIRE2D_EXPORT const char*   ModelName(GamepadModel model);     // "DualSense"
FIRE2D_EXPORT const char*   FamilyName(GamepadFamily family);  // "PlayStation"
FIRE2D_EXPORT const char*   ConnectionName(GamepadConnection c);
FIRE2D_EXPORT const char*   BackendName(GamepadBackend b);

// Возможности модели при полном (HID) драйвере.
FIRE2D_EXPORT uint32_t      FeaturesOf(GamepadModel model);

// Заполнить family/model/name/connection по VID/PID (name - только если пустое).
FIRE2D_EXPORT void          Describe(GamepadInfo& info);

// Подписи.
FIRE2D_EXPORT ButtonLabel   Label(GamepadFamily family, GamepadButton button);
FIRE2D_EXPORT const char*   ButtonName(GamepadFamily family, GamepadModel model, GamepadButton button);
FIRE2D_EXPORT GamepadButton ConfirmButton(GamepadFamily family);
FIRE2D_EXPORT GamepadButton CancelButton(GamepadFamily family);
FIRE2D_EXPORT const char*   ButtonId(GamepadButton button);    // "South", "LeftShoulder" - для конфигов

// Индикатор игрока: битовая маска светодиодов для игрока index (0..), рисунок
// как у консоли модели. 0 - погасить (index < 0) или у модели нет индикатора.
FIRE2D_EXPORT uint8_t       PlayerLedPattern(GamepadModel model, int index);
// Цвет лайтбара по умолчанию для игрока (PlayStation: синий, красный, зелёный, розовый).
FIRE2D_EXPORT void          PlayerLightColor(int index, uint8_t& r, uint8_t& g, uint8_t& b);

// GUID джойстика GLFW (формат SDL): VID - символы 8..11, PID - 16..19 (LE hex).
FIRE2D_EXPORT bool          ParseGlfwGuid(std::string_view guid, uint16_t& vendorId, uint16_t& productId);
// GLFW на Windows помечает XInput-устройства GUID'ом "78696e707574..." ("xinput").
FIRE2D_EXPORT bool          IsXInputGuid(std::string_view guid);
// Имя геймпада браузера: "... (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)" (Chrome)
// или "054c-0ce6-..." (Firefox).
FIRE2D_EXPORT bool          ParseVidPidFromName(std::string_view name, uint16_t& vendorId, uint16_t& productId);

} // namespace Fire2D::Input::GamepadDb
