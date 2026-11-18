#pragma once

#include "Fire2D/Input/InputControl.h"

#include <cstdint>

namespace Fire2D::Input {

enum class BindingKind : uint8_t {
    Single,     // один контрол
    Axis,       // два кнопочных: parts[0] - минус, parts[1] - плюс (A/D -> [-1, 1])
    Vector,     // четыре кнопочных: вверх, вниз, влево, вправо (WASD -> вектор)
};

// Привязка действия. defaults - как задано в коде: переназначение меняет
// parts, ResetOverrides возвращает defaults.
struct InputBinding {
    BindingKind  kind = BindingKind::Single;
    InputControl parts[4];
    InputControl defaults[4];
    float        scale = 1.0f;          // множитель значения: -1 - инверсия оси, чувствительность мыши

    int PartCount() const { return kind == BindingKind::Single ? 1 : kind == BindingKind::Axis ? 2 : 4; }
    InputScheme Scheme() const { return SchemeOf(parts[0].Device()); }
    bool IsOverridden() const {
        for (int i = 0; i < PartCount(); ++i)
            if (!(parts[i] == defaults[i])) return true;
        return false;
    }
};

} // namespace Fire2D::Input
