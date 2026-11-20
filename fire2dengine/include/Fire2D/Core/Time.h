#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::Time {

// Unity-style глобальный access к time-настройкам движка. Все значения -
// process-global state, как `UnityEngine.Time` в Unity.
//
// **Зачем оно отдельно от Application:** настройки тайминга часто меняются из
// game-code, не имеющего ссылки на Application (компоненты, scene-scripts,
// initializers). Единая точка `Time::FixedDeltaTime()` без обращения через
// GetApplication()->FixedStep() - короче и приватнее (game-code не видит
// внутренности Application).

// Шаг fixed-step physics & game logic, секундах. Default 1/50 = 50 Гц (Unity
// default). Типично переопределяется в Game::OnInit на 1/60 для platformer'ов
// или 1/120 для быстрых snappy шутеров. Engine читает это значение в
// Application::Frame для аккумулятора, и Scene::FixedUpdate передаёт его
// component'ам как dt в OnFixedUpdate.
//
// Изменение в runtime безопасно - аккумулятор адаптируется на след. кадре.
FIRE2D_EXPORT void  SetFixedDeltaTime(float dt);
FIRE2D_EXPORT float FixedDeltaTime();

// Сколько времени один кадр может положить в аккумулятор fixed-step'а, секунды
// (Unity `Time.maximumDeltaTime`, default 1/3 s как там). Кадр длиннее (hitch,
// перетаскивание окна, брейкпоинт, загрузка) прогоняет не больше
// max / FixedDeltaTime() шагов, остаток выбрасывается: логика игры на этом
// кадре отстаёт от wall-clock, а не догоняет пачкой шагов (spiral of death,
// всплеск звука у игр, которые пишут звук из fixed-step'а). 0 = без предела.
// Time::DeltaTime() (OnUpdate) остаётся измеренным dt.
FIRE2D_EXPORT void  SetMaximumDeltaTime(float seconds);
FIRE2D_EXPORT float MaximumDeltaTime();

// Per-frame dt текущего кадра в секундах (Unity-equivalent `Time.deltaTime`).
// Application::Frame устанавливает это значение в начале каждого кадра.
//
// **NB:** на OpenGL backend'е dt **snap'ается** к ближайшему N*(1/refresh) если
// в tolerance ±2ms. Это компенсирует отсутствие в OpenGL VBLANK-anchored
// present timing API (которое есть у DXGI/Metal/VK_GOOGLE_display_timing и
// делает Unity на D3D таким ровным). Carry drift копится в realElapsed -
// sum(dt), поэтому **сумма dt всегда сходится к реальному wall-clock - 5s
// timer срабатывает ровно через 5s**. Frame drop корректно представлен как
// N*interval (например 33.33ms = 2 пропущенных кадра на 60Hz).
//
// Snap отключается если: targetFps=0 И refresh не detect'ился (Linux VRR),
// или N=0 (frame быстрее одного refresh interval'а), или drift > 2ms (real
// hitch - game должен его увидеть).
//
// Если ВСЁ ЖЕ нужен strictly raw CPU-clock dt без snap'а - используй
// GetDevice().GetTime() и считай сам. SmoothDeltaTime() - для дополнительного
// EMA-сглаживания поверх snap'нутого dt.
FIRE2D_EXPORT void  SetDeltaTime(float dt);
FIRE2D_EXPORT float DeltaTime();

// Snap'нутый/стабилизированный dt текущего кадра (Unity-equivalent
// `Time.smoothDeltaTime`). Application::Frame устанавливает это значение после
// dt-snap'а (округление к ближайшему целому числу fixedStep'ов при попадании в
// snap-tolerance). Используется кодом который чувствителен к dt jitter'у -
// camera follow с SmoothDamp, parallax, любая variable-dt анимация которая не
// должна "дрожать" от vsync slip'а.
//
// Game-логика (физика, input, gameplay) обычно использует raw dt из OnUpdate.
// SmoothDeltaTime для VISUAL smoothing, не для simulation.
FIRE2D_EXPORT void  SetSmoothDeltaTime(float dt);
FIRE2D_EXPORT float SmoothDeltaTime();

// Номер текущего кадра (Unity `Time.frameCount`): Application::Frame
// увеличивает его в начале каждого кадра, до первого кадра - 0. Для работы
// "раз за кадр" из нескольких мест (скиннинг меша, который рисуют несколько
// камер и трассировка лучей).
FIRE2D_EXPORT void     SetFrameCount(uint64_t frame);
FIRE2D_EXPORT uint64_t FrameCount();

} // namespace Fire2D::Time
