#pragma once

namespace Fire2D {

// Флаг "объект жив", который переживает сам объект. Объект (GameObject, Component)
// отдаёт его через Lifetime() как std::shared_ptr<const ObjectLifetime> и сбрасывает в
// Destroy() и в деструкторе; держатель флага (WeakRef, Action, твины) узнаёт, что объекта
// нет, даже когда память уже освобождена.
struct ObjectLifetime {
    bool alive = true;
};

} // namespace Fire2D
