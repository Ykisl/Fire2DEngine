#pragma once

// Навигация по UI с геймпада и клавиатуры (Unity Navigation): куда переходит
// выделение из Selectable по стрелкам / крестовине / стику.

#include "Fire2D/Core/WeakRef.h"

#include <cstdint>

namespace Fire2D::UI {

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
    Mode                mode = Mode::Automatic;
    WeakRef<Selectable> selectOnUp;      // Explicit; уничтоженный сосед - пусто
    WeakRef<Selectable> selectOnDown;
    WeakRef<Selectable> selectOnLeft;
    WeakRef<Selectable> selectOnRight;
};

} // namespace Fire2D::UI
