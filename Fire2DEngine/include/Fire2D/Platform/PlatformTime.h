#pragma once

// Платформенный фасад для точного кадрового тайминга и present-синхронизации.
// ПОЛИТИКА пейсинга (абсолютная сетка, адаптивная маржа, выбор spin/sleep)
// живёт в Application::Frame - она одинакова на всех ОС. Здесь - только
// МЕХАНИЗМ, который реально различается по платформе. Реализации - per-OS
// translation unit (PlatformTime_Win32.cpp / PlatformTime_Generic.cpp),
// выбирается CMake'ом (см. Fire2DEngine/CMakeLists.txt). Application и Window
// зовут фасад и не содержат #ifdef по ОС.
namespace Fire2D::Platform {

// Поднять разрешение системного таймера (Windows timeBeginPeriod) + создать
// high-res waitable timer. Парный ShutdownTiming. Зовётся из
// Application::InitInfrastructure и ~Application.
void InitTiming();
void ShutdownTiming();

// best-effort precise sleep на RELATIVE длительность sec (high-res waitable
// timer на Windows / sleep_for на прочих). Может вернуться чуть раньше/позже -
// caller дочищает busy-spin'ом до точной метки. sec <= 0 → no-op.
void PreciseSleep(double sec);

// true если PreciseSleep заметно точнее тика ОС (Win10 1803+ high-res timer,
// либо POSIX-путь). false → caller выбирает ЧИСТЫЙ busy-spin (старые Windows:
// качество кадра важнее CPU).
bool HasPreciseSleep();

// CPU pause-хинт внутри busy-spin'а (x86 PAUSE) - уступает execution-ресурсы
// SMT-сиблингу, снижает энергопотребление спина. No-op на прочих арх.
void CpuRelax();

// Синхронизация цикла с композитором после present (Windows DwmFlush -
// сглаживает DWM blit-путь в windowed-режиме). No-op на не-Windows. Caller
// (Window::SwapBuffers) сам гейтит по режиму (Hardware vsync + не fullscreen).
void CompositorWaitVSync();

} // namespace Fire2D::Platform
