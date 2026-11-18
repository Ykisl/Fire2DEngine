#pragma once

// Навигация по UI с геймпада и клавиатуры (Unity Navigation): куда переходит
// выделение из Selectable по стрелкам / крестовине / стику.

#include <cstdint>

namespace Fire2D {

class Selectable;

enum class MoveDirection : uint8_t { None, Left, Up, Right, Down };

struct Navigation {
    enum class Mode : uint8_t {
        None,           // сюда не переходят и отсюда не уходят
        Automatic,      // ближайший Selectable в направлении (в том же Canvas)
        Horizontal,     // как Automatic, только влево / вправо
        Vertical,       // только вверх / вниз
        Explicit,       // заданные соседи
    };
    Mode        mode          = Mode::Automatic;
    Selectable* selectOnUp    = nullptr;   // Explicit
    Selectable* selectOnDown  = nullptr;
    Selectable* selectOnLeft  = nullptr;
    Selectable* selectOnRight = nullptr;
};

} // namespace Fire2D
