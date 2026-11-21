#pragma once

#include "Fire2D/Fire2DExport.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D {

namespace RHI { class IRenderDevice; }

// Профиль кадра по стадиям: время CPU (запись команд, логика) и GPU (метки
// времени устройства, DeviceFeature::GpuTimestamps) - Unity Profiler в миниатюре.
//
//   FIRE2D_PROFILE=1      - отчёт в лог каждые 120 кадров (=N - каждые N)
//   FrameProfiler::Instance().SetEnabled(true);
//   { FIRE2D_PROFILE_SCOPE("My pass"); ... }      // свой отрезок (ProfileScope.h)
//
// Движок размечает: Update, Render (тени, target-камеры по именам объектов,
// сцена: Opaque / Transparent, пост-обработка по эффектам, блики, bloom, вывод
// кадра), Present (CPU - в т.ч. ожидание vsync). Отчёт - средние за окно, мс:
// GPU и CPU каждого отрезка с вложенностью. Выключен - отрезки ничего не стоят.
class FIRE2D_EXPORT FrameProfiler {
public:
    struct Stat {
        std::string name;
        uint32_t    depth  = 0;
        double      cpuMs  = 0.0;   // среднее за кадр
        double      gpuMs  = 0.0;
        bool        hasCpu = false, hasGpu = false;
    };

    static FrameProfiler& Instance();

    void SetEnabled(bool on);
    bool IsEnabled() const { return m_Enabled; }
    int  reportInterval = 120;   // кадров на отчёт; 0 - без лога (только LastReport)

    // Отрезок: CPU + GPU (если устройство умеет; gpu = false - только CPU:
    // логика, ожидание Present).
    void Begin(std::string_view name, bool gpu = true);
    void End();
    // Конец кадра (Application, после Present): время GPU готового кадра,
    // накопление, отчёт раз в reportInterval кадров.
    void EndFrame(RHI::IRenderDevice* device);

    const std::vector<Stat>& LastReport() const { return m_Report; }
    double LastFrameMs() const { return m_ReportFrameMs; }   // средний интервал кадра
    std::string FormatReport() const;

private:
    // Ключ отрезка - путь от корня ("Screen camera/Scene/Opaque"): одноимённые
    // стадии разных камер не сливаются; порядок отчёта - по первому Begin.
    struct Open  { std::string path; uint32_t depth; std::chrono::steady_clock::time_point start; bool gpu; size_t accum; };
    struct Accum { std::string path, name; uint32_t depth = 0; double cpu = 0.0, gpu = 0.0; bool hasCpu = false, hasGpu = false; };
    size_t Find(const std::string& path, std::string_view name, uint32_t depth);
    std::vector<std::string>              m_GpuPath;   // разбор вложенности времени GPU в пути
    void   Report();

    bool                                  m_Enabled = false;
    std::vector<Open>                     m_Open;
    std::vector<Accum>                    m_Accum;
    int                                   m_Frames = 0, m_GpuFrames = 0;
    std::chrono::steady_clock::time_point m_WindowStart{};
    std::vector<Stat>                     m_Report;
    double                                m_ReportFrameMs = 0.0;
    int                                   m_ReportFrames  = 0;
};

} // namespace Fire2D
