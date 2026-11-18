#pragma once

// Переназначение: ждёт первое нажатие игрока и записывает его в привязку.
//
//   m_Rebind = std::make_unique<InputRebind>(jump, jump.BindingIndex(InputScheme::Gamepad));
//   m_Rebind->onComplete = [this](InputControl c) { Save(); };
//   // ... движок сам опрашивает ввод; Escape - отмена.
//
// Слушает устройства схемы этой привязки (клавиатурную - клавиатура и мышь,
// геймпадную - геймпады набора) и только контролы, подходящие части: кнопки
// для кнопочных действий и частей составных привязок, оси / стики для
// одиночных привязок осей и векторов. Нажатие, начатое до старта
// переназначения (например, кнопка меню "Переназначить"), не засчитывается.

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/InputControl.h"

#include <functional>

namespace Fire2D::Input {

class InputAction;

class FIRE2D_EXPORT InputRebind {
public:
    InputRebind(InputAction& action, int bindingIndex, int part = 0);
    ~InputRebind();
    InputRebind(const InputRebind&) = delete;
    InputRebind& operator=(const InputRebind&) = delete;

    std::function<void(InputControl)> onComplete;
    std::function<void()>              onCancel;
    Key         cancelKey = Key::Escape;   // Key::Unknown - без отмены с клавиатуры
    InputScheme scheme;                    // какие устройства слушать (по умолчанию - схема привязки)

    bool IsWaiting() const { return m_Waiting; }
    void Cancel();

    // Кадр (движок зовёт сам для всех ожидающих).
    void Update();

private:
    bool Capture(InputControl& out);

    InputAction& m_Action;
    int          m_Binding;
    int          m_Part;
    bool         m_Waiting = true;
    float        m_StickBaseline[8][4] = {};   // слот x (LeftStick, RightStick, LeftTrigger, RightTrigger)
};

} // namespace Fire2D::Input
