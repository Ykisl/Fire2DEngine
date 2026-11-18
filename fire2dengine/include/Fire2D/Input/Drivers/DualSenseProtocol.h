#pragma once

// Протокол DualSense (PS5) - чистые функции: байты репорта <-> состояние.
// Без ввода-вывода, тестируются headless (EngineTests). Транспорт и поток -
// HidGamepadDevice, драйвер - src/Input/Drivers/DualSenseDriver.
//
// Входные репорты:
//   USB 0x01 (64 Б)          - полное состояние с байта 1
//   BT  0x01 (короткий)      - стики, кнопки, триггеры (до включения расширенного режима)
//   BT  0x31 (78 Б)          - полное состояние с байта 2 + CRC32 (seed 0xA1)
// Выходные: USB 0x02 (48 Б), BT 0x31 (78 Б, CRC32 seed 0xA2). Общий блок - 47 Б.
// Расширенный режим BT включает чтение feature-репорта калибровки 0x05.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/GamepadDevice.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Input::DualSenseProtocol {

inline constexpr uint16_t kProductDualSense     = 0x0CE6;
inline constexpr uint16_t kProductDualSenseEdge = 0x0DF2;

inline constexpr uint8_t kReportInputUsb    = 0x01;
inline constexpr uint8_t kReportInputBt     = 0x31;
inline constexpr uint8_t kReportOutputUsb   = 0x02;
inline constexpr uint8_t kReportOutputBt    = 0x31;
inline constexpr uint8_t kFeatureCalibration = 0x05;
inline constexpr uint8_t kFeaturePairing     = 0x09;
inline constexpr uint8_t kFeatureFirmware    = 0x20;

inline constexpr size_t kInputUsbSize       = 64;
inline constexpr size_t kInputBtSize        = 78;
inline constexpr size_t kOutputUsbSize      = 48;
inline constexpr size_t kOutputBtSize       = 78;
inline constexpr size_t kCommonSize         = 47;
inline constexpr size_t kCalibrationSize    = 41;
inline constexpr size_t kPairingSize        = 20;
inline constexpr size_t kFirmwareSize       = 64;

inline constexpr int kTouchpadWidth  = 1920;
inline constexpr int kTouchpadHeight = 1080;

// Прошивка >= 2.21 (update version 0x0215): "вибрация v2" (флаг 0x04 в valid_flag2).
inline constexpr uint16_t kFirmwareVibrationV2 = 0x0215;

// Калибровка гироскопа/акселерометра (feature 0x05). Без неё - заводские
// номиналы: гироскоп 2000 град/с на 32768, акселерометр 8192 на 1 g.
struct Calibration {
    bool  valid = false;
    float gyroBias[3]  = { 0, 0, 0 };
    float gyroScale[3] = { 2000.0f / 32768.0f, 2000.0f / 32768.0f, 2000.0f / 32768.0f }; // град/с на единицу
    float accelBias[3]  = { 0, 0, 0 };
    float accelScale[3] = { 1.0f / 8192.0f, 1.0f / 8192.0f, 1.0f / 8192.0f };            // g на единицу
};

// data - feature-репорт 0x05 целиком (data[0] = 0x05). Невалидные значения
// (нулевые знаменатели, невозможные диапазоны) -> заводские номиналы, valid = false.
FIRE2D_EXPORT Calibration ParseCalibration(const uint8_t* data, size_t size);
// update version прошивки из feature 0x20 (байты 44..45); 0 - не удалось.
FIRE2D_EXPORT uint16_t    ParseFirmwareUpdateVersion(const uint8_t* data, size_t size);
// MAC контроллера из feature 0x09 ("aa:bb:cc:dd:ee:ff"); "" - не удалось.
FIRE2D_EXPORT bool        ParsePairingMac(const uint8_t* data, size_t size, char out[18]);

// Входной репорт целиком (data[0] = report id). bluetooth - тип соединения
// (у USB и короткого BT-репорта один id 0x01). crcOk (если не null) - для 0x31:
// совпал ли CRC. Возвращает false - не репорт состояния.
FIRE2D_EXPORT bool ParseInputReport(const uint8_t* data, size_t size, bool bluetooth,
                                    const Calibration& cal, GamepadState& state,
                                    bool* crcOk = nullptr);

// Общий 47-байтный блок выхода по желаемому состоянию.
FIRE2D_EXPORT void BuildCommon(const GamepadOutput& out, bool vibrationV2, uint8_t common[kCommonSize]);
// Блок "погасить лайтбар" для инициализации (у BT лайтбар после подключения
// крутит синюю анимацию, пока её не сбросить).
FIRE2D_EXPORT void BuildLightbarReset(uint8_t common[kCommonSize]);
// Упаковать блок в выходной репорт. Возвращает размер (kOutputUsbSize / kOutputBtSize).
FIRE2D_EXPORT size_t WrapOutputReport(const uint8_t common[kCommonSize], bool bluetooth,
                                      uint8_t* report, size_t capacity);

// CRC32 (IEEE) BT-репортов: seed-байт (0xA1 вход, 0xA2 выход, 0xA3 feature) + данные.
FIRE2D_EXPORT uint32_t BtCrc(uint8_t seed, const uint8_t* data, size_t size);

// Кодирование эффектов триггера (параметры зажимаются в допустимые диапазоны).
FIRE2D_EXPORT TriggerEffectData EffectOff();
FIRE2D_EXPORT TriggerEffectData EffectFeedback(int startZone, int strength);
FIRE2D_EXPORT TriggerEffectData EffectWeapon(int startZone, int endZone, int strength);
FIRE2D_EXPORT TriggerEffectData EffectVibration(int startZone, int amplitude, int frequency);

} // namespace Fire2D::Input::DualSenseProtocol
