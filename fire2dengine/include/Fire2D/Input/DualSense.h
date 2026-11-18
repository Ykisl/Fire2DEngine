#pragma once

// DualSense (PS5): возможности сверх общего API Gamepad - адаптивные триггеры и
// светодиод кнопки Mute. Общее (вибрация, лайтбар, номер игрока, гироскоп,
// тачпад, батарея) - методы Gamepad, одинаковые для всех моделей.
//
//   if (auto* ds = pad->DualSense()) {
//       ds->SetRightTriggerEffect(TriggerEffect::Weapon(3, 6, 8));   // "спуск" пистолета
//       ds->SetMicLed(MicLed::Pulse);
//   }
//
// Ход триггера - 10 зон: 0 (отпущен) .. 9 (до упора). Сила / амплитуда - 1..8.
// Значения вне диапазона зажимаются. Эффект держится, пока его не сменят;
// при выходе из игры движок сбрасывает триггеры в Off.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/GamepadDevice.h"

namespace Fire2D::Input {

class Gamepad;

struct FIRE2D_EXPORT TriggerEffect {
    TriggerEffectData data = kTriggerEffectOff;

    // Без сопротивления.
    static TriggerEffect Off();
    // Постоянное сопротивление от зоны start до упора.
    static TriggerEffect Feedback(int startZone, int strength);
    // "Спуск": сопротивление между start (2..7) и end (start+1..8), затем щелчок -
    // за end триггер проваливается.
    static TriggerEffect Weapon(int startZone, int endZone, int strength);
    // Вибрация триггера от зоны start: amplitude 1..8, frequency 1..255 Гц.
    static TriggerEffect Vibration(int startZone, int amplitude, int frequency);
    // Готовые 11 байт протокола (эффекты сообщества: bow, galloping, machine...).
    static TriggerEffect Raw(const TriggerEffectData& bytes);

    bool operator==(const TriggerEffect&) const = default;
};

class FIRE2D_EXPORT DualSenseControls {
public:
    void SetLeftTriggerEffect (const TriggerEffect& e);
    void SetRightTriggerEffect(const TriggerEffect& e);
    void SetMicLed(MicLed mode);

    TriggerEffect LeftTriggerEffect()  const;
    TriggerEffect RightTriggerEffect() const;
    MicLed        GetMicLed() const;
    bool          IsEdge() const;   // DualSense Edge (задние лепестки, Fn)

private:
    friend class Gamepad;
    explicit DualSenseControls(Gamepad& pad) : m_Pad(pad) {}
    Gamepad& m_Pad;
};

} // namespace Fire2D::Input
