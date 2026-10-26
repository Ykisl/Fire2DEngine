#include "Fire2D/Platform/PlatformTime.h"

#include <chrono>
#include <thread>

// Портируемый fallback (Linux / macOS / Emscripten и любой не-Windows):
// sleep_for + busy-spin хвост, как было в не-Windows ветке пейсера. Точную
// POSIX-реализацию (clock_nanosleep, sched_yield) можно добавить отдельно -
// фасад это позволяет без правок Application.
namespace Fire2D::Platform {

void InitTiming() {
    // На POSIX разрешение таймера обычно уже достаточно высокое; высокоточный
    // путь (clock_nanosleep) - отдельная задача. Здесь no-op.
}

void ShutdownTiming() {}

void PreciseSleep(double sec) {
    if (sec <= 0.0) {
        return;
    }
    std::this_thread::sleep_for(
        std::chrono::microseconds((long long)(sec * 1'000'000.0)));
}

bool HasPreciseSleep() {
    // sleep_for + spin-хвост (поведение прежней не-Windows ветки). Не pure-spin.
    return true;
}

void CpuRelax() {
#if defined(__i386__) || defined(__x86_64__)
    __builtin_ia32_pause();   // x86 PAUSE
#endif
    // ARM / WASM / прочие - no-op
}

void CompositorWaitVSync() {
    // Не-Windows: композитор не на GL present-пути - синхронизировать нечего.
}

} // namespace Fire2D::Platform
