#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Core/Log.h"

#include <windows.h>
#include <timeapi.h>
#include <dwmapi.h>

// Флаг high-res waitable timer добавлен в Win10 1803 SDK. Определяем сами,
// если сборка идёт против более старых заголовков (значение из docs).
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
    #define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace Fire2D::Platform {

namespace {
HANDLE s_HiResTimer = nullptr;   // null при Windows < 1803 → pure-spin fallback
bool   s_PeriodSet  = false;
}

void InitTiming() {
    // timeBeginPeriod(1) - стандарт для игр: без него sleep будит поток с
    // гранулярностью таймера ОС (15.6ms default; Win11 - per-process).
    if (timeBeginPeriod(1) == TIMERR_NOERROR) {
        s_PeriodSet = true;
    }

    // Высокоточный waitable-timer (Win10 1803+): гранулярность ~0.5ms против
    // ~1-1.5ms у обычного sleep. NULL при Windows < 1803 / Win8 - на неподдер-
    // живаемый флаг функция возвращает NULL (HasPreciseSleep → false →
    // Application идёт чистым busy-spin'ом).
    s_HiResTimer = CreateWaitableTimerExW(
        nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);

    if (s_HiResTimer) {
        FIRE2D_INFO("Frame pacing: high-resolution waitable timer active (~0.5ms)");
    } else {
        FIRE2D_INFO("Frame pacing: high-res timer unavailable (Windows < 1803) "
                    "- fallback на чистый busy-spin (качество > CPU)");
    }
}

void ShutdownTiming() {
    if (s_HiResTimer) {
        CloseHandle(s_HiResTimer);
        s_HiResTimer = nullptr;
    }
    if (s_PeriodSet) {
        timeEndPeriod(1);
        s_PeriodSet = false;
    }
}

void PreciseSleep(double sec) {
    if (sec <= 0.0) {
        return;
    }
    if (s_HiResTimer) {
        // Relative due-time в 100ns-тиках (отрицательное = относительное).
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(sec * 1.0e7);
        if (due.QuadPart < 0 &&
            SetWaitableTimerEx(s_HiResTimer, &due, 0, nullptr, nullptr, nullptr, 0)) {
            WaitForSingleObject(s_HiResTimer, INFINITE);
            return;
        }
    }
    // Defensive fallback (на Application-пути не достигается: при отсутствии
    // таймера HasPreciseSleep == false → caller pure-spin'ит, не зовёт это).
    Sleep((DWORD)(sec * 1000.0));
}

bool HasPreciseSleep() {
    return s_HiResTimer != nullptr;
}

void CpuRelax() {
    YieldProcessor();   // x86 PAUSE / ARM YIELD - макрос winnt.h
}

void CompositorWaitVSync() {
    DwmFlush();
}

} // namespace Fire2D::Platform
