#pragma once

namespace Fire2D::Input {

// Портируемый enum клавиш. Значения плотные (0..Count-1), не зависят от
// конкретного бэкенда. Каждый бэкенд (GLFW, libctru, ...) сам мапит свои
// коды в эти.
enum class Key : int {
    Unknown = -1,

    // Буквы
    A = 0, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    // Цифры (верхний ряд)
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

    // Функциональные
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    // Стрелки
    Up, Down, Left, Right,

    // Именованные
    Space, Enter, Escape, Tab, Backspace, Delete,
    Insert, Home, End, PageUp, PageDown,

    // Модификаторы
    LShift, RShift, LCtrl, RCtrl, LAlt, RAlt, LSuper, RSuper,

    // Пунктуация / служебные
    Minus, Equals, LBracket, RBracket, Backslash,
    Semicolon, Apostrophe, Comma, Period, Slash, GraveAccent,

    Count,
};

} // namespace Fire2D::Input
