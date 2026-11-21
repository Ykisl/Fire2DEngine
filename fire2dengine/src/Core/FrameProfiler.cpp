#include "Fire2D/Core/FrameProfiler.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>
#include <cstdio>

namespace Fire2D {

FrameProfiler& FrameProfiler::Instance() {
    static FrameProfiler s;
    return s;
}

void FrameProfiler::SetEnabled(bool on) {
    if (on == m_Enabled) return;
    m_Enabled = on;
    m_Open.clear();
    m_Accum.clear();
    m_Frames = m_GpuFrames = 0;
    m_WindowStart = std::chrono::steady_clock::now();
}

size_t FrameProfiler::Find(const std::string& path, std::string_view name, uint32_t depth) {
    for (size_t i = 0; i < m_Accum.size(); ++i)
        if (m_Accum[i].path == path) return i;
    Accum a;
    a.path  = path;
    a.name  = std::string(name);
    a.depth = depth;
    m_Accum.push_back(std::move(a));
    return m_Accum.size() - 1;
}

void FrameProfiler::Begin(std::string_view name, bool gpu) {
    if (!m_Enabled) return;
    const uint32_t depth = uint32_t(m_Open.size());
    std::string path = m_Open.empty() ? std::string(name) : m_Open.back().path + "/" + std::string(name);
    const size_t accum = Find(path, name, depth);
    m_Open.push_back({ std::move(path), depth, std::chrono::steady_clock::now(), gpu, accum });
    if (gpu)
        if (RHI::IRenderDevice* d = Graphics::CurrentDevice()) d->BeginGpuTimer(m_Accum[accum].name.c_str());
}

void FrameProfiler::End() {
    if (!m_Enabled || m_Open.empty()) return;
    if (m_Open.back().gpu)
        if (RHI::IRenderDevice* d = Graphics::CurrentDevice()) d->EndGpuTimer();
    const Open o = std::move(m_Open.back());
    m_Open.pop_back();
    Accum& a = m_Accum[o.accum];
    a.cpu += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - o.start).count();
    a.hasCpu = true;
}

void FrameProfiler::EndFrame(RHI::IRenderDevice* device) {
    if (!m_Enabled) return;
    if (m_Frames == 0 && m_GpuFrames == 0) m_WindowStart = std::chrono::steady_clock::now();
    ++m_Frames;
    std::vector<RHI::GpuTiming> gpu;
    if (device && device->ReadGpuTimings(gpu)) {
        ++m_GpuFrames;
        // Путь отрезка GPU - по вложенности (отрезки идут в порядке Begin).
        m_GpuPath.clear();
        for (const RHI::GpuTiming& t : gpu) {
            m_GpuPath.resize(t.depth);
            std::string path;
            for (const std::string& p : m_GpuPath) path += p + "/";
            path += t.name;
            m_GpuPath.push_back(t.name);
            Accum& a = m_Accum[Find(path, t.name, t.depth)];
            a.gpu += t.milliseconds;
            a.hasGpu = true;
        }
    }
    if (reportInterval > 0 && m_Frames >= reportInterval) Report();
}

void FrameProfiler::Report() {
    const auto now = std::chrono::steady_clock::now();
    m_ReportFrameMs = std::chrono::duration<double, std::milli>(now - m_WindowStart).count() / double(std::max(m_Frames, 1));
    m_ReportFrames  = m_Frames;
    m_Report.clear();
    for (const Accum& a : m_Accum) {
        Stat s;
        s.name   = a.name;   // полный путь - a.path
        s.depth  = a.depth;
        s.hasCpu = a.hasCpu;
        s.hasGpu = a.hasGpu && m_GpuFrames > 0;
        s.cpuMs  = a.cpu / double(std::max(m_Frames, 1));
        s.gpuMs  = s.hasGpu ? a.gpu / double(m_GpuFrames) : 0.0;
        m_Report.push_back(std::move(s));
    }
    FIRE2D_INFO(FormatReport());
    m_Accum.clear();
    m_Frames = m_GpuFrames = 0;
    m_WindowStart = now;
}

std::string FrameProfiler::FormatReport() const {
    char line[256];
    std::snprintf(line, sizeof(line), "Profile (%d frames): frame %.2f ms (%.1f fps)\n      GPU ms    CPU ms   stage",
                  m_ReportFrames, m_ReportFrameMs, m_ReportFrameMs > 0.0 ? 1000.0 / m_ReportFrameMs : 0.0);
    std::string out = line;
    for (const Stat& s : m_Report) {
        char gpu[16] = "        -", cpu[16] = "        -";
        if (s.hasGpu) std::snprintf(gpu, sizeof(gpu), "%9.2f", s.gpuMs);
        if (s.hasCpu) std::snprintf(cpu, sizeof(cpu), "%9.2f", s.cpuMs);
        std::snprintf(line, sizeof(line), "\n   %s %s   %*s%s", gpu, cpu, int(s.depth * 2), "", s.name.c_str());
        out += line;
    }
    return out;
}

} // namespace Fire2D
