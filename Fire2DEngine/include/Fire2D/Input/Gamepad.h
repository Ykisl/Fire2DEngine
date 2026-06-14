#pragma once

namespace Fire2D::Input {

// Абстрактная схема Xbox-подобного геймпада - базис, в который маппятся
// все реальные устройства (DualSense, Switch Pro, 3DS и т.п.). Сами
// физические названия остаются через алиасы ниже.
enum class GamepadButton : int {
    A, B, X, Y,
    LB, RB,                 // Left/Right bumper (shoulder)
    LS, RS,                 // Клик стиками
    Back, Start, Guide,     // Select / Menu / Home/PS
    DPadUp, DPadDown, DPadLeft, DPadRight,

    Count,
};

enum class GamepadAxis : int {
    LeftX,  LeftY,
    RightX, RightY,
    LeftTrigger, RightTrigger, // [0..1]

    Count,
};

// --- DualSense (PS5) -------------------------------------------------------
// Расположение кнопок: Triangle(top)/Circle(right)/Cross(bottom)/Square(left).
// На Xbox-схеме: A=bottom, B=right, X=left, Y=top - совпадает один-в-один.
namespace DualSense {
    inline constexpr GamepadButton Cross    = GamepadButton::A;
    inline constexpr GamepadButton Circle   = GamepadButton::B;
    inline constexpr GamepadButton Square   = GamepadButton::X;
    inline constexpr GamepadButton Triangle = GamepadButton::Y;
    inline constexpr GamepadButton L1       = GamepadButton::LB;
    inline constexpr GamepadButton R1       = GamepadButton::RB;
    inline constexpr GamepadButton L3       = GamepadButton::LS;
    inline constexpr GamepadButton R3       = GamepadButton::RS;
    inline constexpr GamepadButton Share    = GamepadButton::Back;
    inline constexpr GamepadButton Options  = GamepadButton::Start;
    inline constexpr GamepadButton PS       = GamepadButton::Guide;
    inline constexpr GamepadAxis   L2       = GamepadAxis::LeftTrigger;
    inline constexpr GamepadAxis   R2       = GamepadAxis::RightTrigger;
}

// --- Nintendo 3DS ----------------------------------------------------------
// Кнопки A/B/X/Y у Nintendo размещены зеркально относительно Xbox:
// 3DS A = справа (Xbox B), 3DS B = снизу (Xbox A), и т.д.
namespace N3DS {
    inline constexpr GamepadButton A      = GamepadButton::B;
    inline constexpr GamepadButton B      = GamepadButton::A;
    inline constexpr GamepadButton X      = GamepadButton::Y;
    inline constexpr GamepadButton Y      = GamepadButton::X;
    inline constexpr GamepadButton L      = GamepadButton::LB;
    inline constexpr GamepadButton R      = GamepadButton::RB;
    inline constexpr GamepadButton Start  = GamepadButton::Start;
    inline constexpr GamepadButton Select = GamepadButton::Back;
    // Circle Pad (аналоговый слайдер) - LeftX/LeftY.
    // C-Stick на New 3DS - RightX/RightY.
    // ZL/ZR - LeftTrigger/RightTrigger как оси 0/1.
}

} // namespace Fire2D::Input
