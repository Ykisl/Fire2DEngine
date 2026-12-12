#include "Fire2D/Core/FramePacer.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Platform/PlatformTime.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace Fire2D::detail {

static double WallSeconds() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void FramePacer::Initialize(double refreshRate, int targetFps) {
    *this = FramePacer{};
    m_RefreshRate = refreshRate;
    SetTargetFps(targetFps);
    if (m_TargetInterval > 0.0) {
        FIRE2D_INFO((std::string("dt-snap: anchored to ") +
                     std::to_string((int)std::round(1.0 / m_TargetInterval)) +
                     "Hz (interval " +
                     std::to_string(m_TargetInterval * 1000.0) + "ms)").c_str());
    } else {
        FIRE2D_INFO("dt-snap: disabled (no refresh detected / no targetFps)");
    }
}

void FramePacer::ResetClock(double deviceTime) {
    m_AppStartTime = deviceTime;
    m_TotalDtReturned = 0.0;
    // После фона переустановить также сетку software pacing и wall-clock dt.
    // Иначе даже при сброшенных часах устройства в dt попадёт вся пауза.
    m_LastFrameWall = 0.0;
    m_WallFrameDt = 0.0;
    m_FrameCapInit = false;
    m_FastFrameStreak = 0;
    m_VsyncOverrideLatch = false;
    m_VblankLocked = false;
    m_PacingActiveDiag = false;
}

void FramePacer::SetTargetFps(int fps) {
    m_TargetFps = std::max(0, fps);
    m_FrameCapInit = false;
    const double hz = m_TargetFps > 0 ? m_TargetFps : m_RefreshRate;
    m_TargetInterval = hz > 0.0 ? 1.0 / hz : 0.0;
}

void FramePacer::BeginFrame(VsyncMode mode, bool fullscreen, double wallNow) {
    // При смене режима окна может измениться поведение драйверного VSync.
    if (fullscreen != m_WasFullscreen) {
        m_WasFullscreen = fullscreen;
        m_VsyncOverrideLatch = false;
        m_FastFrameStreak = 0;
        m_FrameCapInit = false;
    }

    m_WallFrameDt = m_LastFrameWall > 0.0
        ? std::max(0.0, wallNow - m_LastFrameWall)
        : (m_TargetInterval > 0.0 ? m_TargetInterval : 1.0 / 60.0);
    if (!m_VsyncOverrideLatch && mode != VsyncMode::Off &&
        m_TargetInterval > 0.0 && m_LastFrameWall > 0.0) {
        if (m_WallFrameDt < m_TargetInterval * 0.5) {
            if (++m_FastFrameStreak >= 32) {
                m_VsyncOverrideLatch = true;
                FIRE2D_WARN("vsync requested but frames outpace refresh "
                            "(driver override?) - software pacing on");
            }
        } else {
            m_FastFrameStreak = 0;
        }
    }
    m_LastFrameWall = wallNow;

    // В окне компенсируем DWM. В fullscreen второй wait поверх
    // работающего аппаратного VSync может вдвое снизить FPS.
    m_PacingActiveDiag = m_TargetInterval > 0.0 &&
        (m_TargetFps > 0 || mode == VsyncMode::Software ||
         (mode == VsyncMode::Hardware && (!fullscreen || m_VsyncOverrideLatch)));
    m_VblankLocked = m_TargetFps == 0 && mode == VsyncMode::Hardware && !m_VsyncOverrideLatch;
}

void FramePacer::WaitForFrame(VsyncMode mode, bool fullscreen) {
    BeginFrame(mode, fullscreen, WallSeconds());
    if (!m_PacingActiveDiag) return;

    const double interval = m_TargetInterval;
    const double tNow = WallSeconds();
    if (!m_FrameCapInit) {
        m_NextFramePoint = tNow;
        m_FrameCapInit = true;
    }
    m_NextFramePoint += interval;
    if (tNow < m_NextFramePoint) {
        // Стратегия ожидания метки (механизм - за Platform-фасадом):
        //  - есть precise sleep (Win 1803+ high-res timer / не-Windows
        //    sleep_for): дешёвый sleep до (дедлайн - адаптивная маржа),
        //    затем busy-spin хвост - точно и почти без CPU;
        //  - нет precise sleep (старые Windows): ЧИСТЫЙ busy-spin весь
        //    зазор, sleep-стадия пропущена (sleep там дал бы ~1-2ms jitter
        //    → микроподёргивания; качество важнее CPU - спиним только
        //    idle-зазор кадра, не work).
        // Адаптивная маржа учит фактический overshoot precise-sleep'а и
        // расширяет busy-wait зону под точность системы (decay при стабильности).
        const bool pureSpin = !Platform::HasPreciseSleep();
        const double sleepUntil = m_NextFramePoint - m_SleepMargin;
        if (!pureSpin && sleepUntil > tNow) {
            Platform::PreciseSleep(sleepUntil - tNow);
            const double overshoot = WallSeconds() - sleepUntil;
            if (overshoot > m_SleepMargin * 0.8) {
                m_SleepMargin = std::min(overshoot * 1.5, interval * 0.8);
            }
        }

        while (WallSeconds() < m_NextFramePoint) { Platform::CpuRelax(); }
    } else {
        // Опоздали к дедлайну (sleep промахнулся за m_NextFramePoint, либо
        // кадр-работа >= interval). Ординарный overshoot: точку НЕ сбрасываем
        // к tNow - держим АБСОЛЮТНУЮ сетку (m_NextFramePoint уже на +interval),
        // следующий sleep самокоротится, долгосрочная частота = ровно
        // 1/interval. Сброс к now превращал бы каждый overshoot в
        // перманентную потерю fps (144→~139) и давал бы нерегулярные скачки
        // интервала → рывки в software-режиме. Только при ГРУБОМ отставании
        // (> 1 лишнего интервала: пауза/подгрузка/debug-стоп) ре-анкорим к
        // now - чтобы не копить backlog и не догонять burst-рендером.
        if (tNow - m_NextFramePoint > interval) {
            m_NextFramePoint = tNow;
        }
    }

    // Floor маржи: с precise sleep'ом (high-res timer ~0.5ms) busy-spin'у
    // нужно меньше запаса, чем под грубый sleep (~1.5ms) - меньше холостого
    // спина. (При pure-spin маржа не используется - sleep-стадии нет.)
    const double marginFloor = Platform::HasPreciseSleep() ? 0.0006 : 0.0015;
    m_SleepMargin = std::max(marginFloor, m_SleepMargin * 0.998);
}

float FramePacer::MeasureDeltaTime(double deviceTime) {
    // Учитываем уже отданное игре время. Если часы устройства отстают
    // от округлённого времени, отрицательный dt в игру не отдаём.
    const double rawDt = std::max(0.0, deviceTime - m_AppStartTime - m_TotalDtReturned);
    float dt = static_cast<float>(rawDt);
    if (m_TargetInterval > 0.0) {
        if (m_VblankLocked) {
            // Реальный пропуск кадра даёт несколько интервалов развёртки.
            const double n = std::max(1.0, std::round(rawDt / m_TargetInterval));
            dt = static_cast<float>(n * m_TargetInterval);
        } else {
            // При свободном выводе GetTime может меняться лишь раз за
            // несколько кадров. Для движения используем steady_clock.
            dt = static_cast<float>(m_WallFrameDt);
        }
    }
    m_TotalDtReturned += dt;
    return dt;
}

} // namespace Fire2D::detail
