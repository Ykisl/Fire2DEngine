#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Platform/GraphicsOutput.h"

namespace Fire2D::detail {

// Wall-clock задаёт ритм ожидания. Часы устройства могут идти ступенями
// по vblank, поэтому читаем их отдельно, после ожидания.
class FIRE2D_EXPORT FramePacer {
public:
    void Initialize(double refreshRate, int targetFps);
    void ResetClock(double deviceTime);
    void SetTargetFps(int fps);
    int TargetFps() const { return m_TargetFps; }
    double TargetInterval() const { return m_TargetInterval; }
    bool SoftPacingActive() const { return m_PacingActiveDiag; }
    bool VsyncOverrideLatched() const { return m_VsyncOverrideLatch; }

    void WaitForFrame(VsyncMode mode, bool fullscreen);
    // Расчёт без ожидания, с явной временной меткой для тестов.
    void BeginFrame(VsyncMode mode, bool fullscreen, double wallNow);
    float MeasureDeltaTime(double deviceTime);

private:
    double m_WallFrameDt = 0.0;
    bool   m_VblankLocked = false;
    // Frame cap state (см. SetTargetFps).
    int    m_TargetFps      = 0;
    double m_NextFramePoint = 0.0;
    bool   m_FrameCapInit   = false;
    double m_SleepMargin    = 0.0015;   // адаптивная busy-wait зона pacing'а

    // Детект драйверного vsync-override (панель NVIDIA/AMD "Vsync Off").
    // В windowed software-vsync активен всегда (DWM-путь); в fullscreen
    // драйверу доверяем, но если vsync запрошен, а wall-clock интервалы
    // между кадрами стабильно короче половины refresh'а - swap не блокирует
    // → латчим software pacing до смены оконного режима.
    double m_LastFrameWall      = 0.0;
    int    m_FastFrameStreak    = 0;
    bool   m_VsyncOverrideLatch = false;
    bool   m_WasFullscreen      = false;
    bool   m_PacingActiveDiag   = false;   // телеметрия: pacing в посл. Frame

    double m_RefreshRate     = 0.0;
    double m_TargetInterval  = 0.0;
    double m_AppStartTime    = 0.0;
    double m_TotalDtReturned = 0.0;
};

} // namespace Fire2D::detail
