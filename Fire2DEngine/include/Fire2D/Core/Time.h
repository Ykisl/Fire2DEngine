#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D::Time {

// Unity-style глобальный access к time-настройкам движка. Все значения —
// process-global state, как `UnityEngine.Time` в Unity.
//
// **Зачем оно отдельно от Application:** настройки тайминга часто меняются из
// game-code, не имеющего ссылки на Application (компоненты, scene-scripts,
// initializers). Единая точка `Time::FixedDeltaTime()` без обращения через
// GetApplication()->FixedStep() — короче и приватнее (game-code не видит
// внутренности Application).

// Шаг fixed-step physics & game logic, секундах. Default 1/50 = 50 Гц (Unity
// default). Типично переопределяется в Game::OnInit на 1/60 для platformer'ов
// или 1/120 для быстрых snappy шутеров. Engine читает это значение в
// Application::Frame для аккумулятора, и Scene::FixedUpdate передаёт его
// component'ам как dt в OnFixedUpdate.
//
// Изменение в runtime безопасно — аккумулятор адаптируется на след. кадре.
FIRE2D_EXPORT void  SetFixedDeltaTime(float dt);
FIRE2D_EXPORT float FixedDeltaTime();

} // namespace Fire2D::Time
