#pragma once

// Имена клавиш в порядке enum Key: id (для сохранения, = имя в enum) и
// подпись для подсказок.

#include "Fire2D/Input/Keys.h"

namespace Fire2D::Input {

struct KeyNames { const char* id; const char* display; };

inline constexpr KeyNames kKeyNames[] = {
    { "A", "A" }, { "B", "B" }, { "C", "C" }, { "D", "D" }, { "E", "E" }, { "F", "F" }, { "G", "G" },
    { "H", "H" }, { "I", "I" }, { "J", "J" }, { "K", "K" }, { "L", "L" }, { "M", "M" }, { "N", "N" },
    { "O", "O" }, { "P", "P" }, { "Q", "Q" }, { "R", "R" }, { "S", "S" }, { "T", "T" }, { "U", "U" },
    { "V", "V" }, { "W", "W" }, { "X", "X" }, { "Y", "Y" }, { "Z", "Z" },
    { "Num0", "0" }, { "Num1", "1" }, { "Num2", "2" }, { "Num3", "3" }, { "Num4", "4" },
    { "Num5", "5" }, { "Num6", "6" }, { "Num7", "7" }, { "Num8", "8" }, { "Num9", "9" },
    { "F1", "F1" }, { "F2", "F2" }, { "F3", "F3" }, { "F4", "F4" }, { "F5", "F5" }, { "F6", "F6" },
    { "F7", "F7" }, { "F8", "F8" }, { "F9", "F9" }, { "F10", "F10" }, { "F11", "F11" }, { "F12", "F12" },
    { "Up", "Up" }, { "Down", "Down" }, { "Left", "Left" }, { "Right", "Right" },
    { "Space", "Space" }, { "Enter", "Enter" }, { "Escape", "Esc" }, { "Tab", "Tab" },
    { "Backspace", "Backspace" }, { "Delete", "Delete" }, { "Insert", "Insert" }, { "Home", "Home" },
    { "End", "End" }, { "PageUp", "Page Up" }, { "PageDown", "Page Down" },
    { "LShift", "Left Shift" }, { "RShift", "Right Shift" }, { "LCtrl", "Left Ctrl" }, { "RCtrl", "Right Ctrl" },
    { "LAlt", "Left Alt" }, { "RAlt", "Right Alt" }, { "LSuper", "Left Win" }, { "RSuper", "Right Win" },
    { "Minus", "-" }, { "Equals", "=" }, { "LBracket", "[" }, { "RBracket", "]" }, { "Backslash", "\\" },
    { "Semicolon", ";" }, { "Apostrophe", "'" }, { "Comma", "," }, { "Period", "." }, { "Slash", "/" },
    { "GraveAccent", "`" },
};
static_assert(sizeof(kKeyNames) / sizeof(kKeyNames[0]) == size_t(Key::Count),
              "kKeyNames must list every Key in enum order");

} // namespace Fire2D::Input
