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

// Raw per-frame dt текущего кадра в секундах (Unity-equivalent
// `Time.deltaTime`). Application::Frame устанавливает это значение в начале
// каждого кадра. Это RAW dt без snap/smoothing — то, что вернул glfwGetTime
// между прошлым и текущим кадрами. Используется в Scene::Update/OnUpdate и
// game logic, где нужно настоящее прошедшее время.
//
// Для visual smoothing (camera, parallax, UI anim) бери SmoothDeltaTime().
FIRE2D_EXPORT void  SetDeltaTime(float dt);
FIRE2D_EXPORT float DeltaTime();

// Snap'нутый/стабилизированный dt текущего кадра (Unity-equivalent
// `Time.smoothDeltaTime`). Application::Frame устанавливает это значение после
// dt-snap'а (округление к ближайшему целому числу fixedStep'ов при попадании в
// snap-tolerance). Используется кодом который чувствителен к dt jitter'у —
// camera follow с SmoothDamp, parallax, любая variable-dt анимация которая не
// должна "дрожать" от vsync slip'а.
//
// Game-логика (физика, input, gameplay) обычно использует raw dt из OnUpdate.
// SmoothDeltaTime для VISUAL smoothing, не для simulation.
FIRE2D_EXPORT void  SetSmoothDeltaTime(float dt);
FIRE2D_EXPORT float SmoothDeltaTime();

} // namespace Fire2D::Time
