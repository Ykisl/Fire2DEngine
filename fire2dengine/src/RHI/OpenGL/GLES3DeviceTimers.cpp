#include "RHI/OpenGL/GLES3Device.h"

#include <cstring>

namespace Fire2D::RHI {

// Время на GPU через EXT_disjoint_timer_query: метки времени (glQueryCounterEXT
// GL_TIMESTAMP_EXT) в начале и конце отрезка. Кадр закрывается в ReadGpuTimings
// (раз в кадр, после SwapBuffers) и ждёт в очереди, пока GPU его выполнит; кадр,
// где GPU сбился (GL_GPU_DISJOINT_EXT - смена частоты, переключение), отброшен.

void GLES3Device::InitTimers() {
    GLint numExt = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExt);
    bool ext = false;
    for (GLint i = 0; i < numExt && !ext; ++i) {
        const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
        ext = e && std::strcmp(e, "GL_EXT_disjoint_timer_query") == 0;
    }
#ifndef __EMSCRIPTEN__
    m_HasTimers = ext && glad_glQueryCounterEXT && glad_glGetQueryObjectui64vEXT;
#else
    m_HasTimers = false;
#endif
    if (m_HasTimers) {
        GLint disjoint = 0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);   // сброс флага до первого кадра
    }
}

void GLES3Device::ShutdownTimers() {
    for (auto& f : m_TimerPending)
        for (auto& s : f) { glDeleteQueries(1, &s.begin); if (s.end) glDeleteQueries(1, &s.end); }
    for (auto& s : m_TimerFrame) { glDeleteQueries(1, &s.begin); if (s.end) glDeleteQueries(1, &s.end); }
    if (!m_TimerPool.empty()) glDeleteQueries(GLsizei(m_TimerPool.size()), m_TimerPool.data());
    m_TimerPending.clear();
    m_TimerFrame.clear();
    m_TimerPool.clear();
    m_TimerStack.clear();
}

GLuint GLES3Device::AcquireTimerQuery() {
    if (!m_TimerPool.empty()) {
        const GLuint q = m_TimerPool.back();
        m_TimerPool.pop_back();
        return q;
    }
    GLuint q = 0;
    glGenQueries(1, &q);
    return q;
}

void GLES3Device::BeginGpuTimer(const char* name) {
    if (!m_HasTimers) return;
#ifndef __EMSCRIPTEN__
    GlTimerScope s;
    s.name  = name ? name : "";
    s.depth = uint32_t(m_TimerStack.size());
    s.begin = AcquireTimerQuery();
    glQueryCounterEXT(s.begin, GL_TIMESTAMP_EXT);
    m_TimerFrame.push_back(std::move(s));
    m_TimerStack.push_back(uint32_t(m_TimerFrame.size() - 1));
#else
    (void)name;
#endif
}

void GLES3Device::EndGpuTimer() {
    if (m_TimerStack.empty()) return;
    const uint32_t index = m_TimerStack.back();
    m_TimerStack.pop_back();
#ifndef __EMSCRIPTEN__
    if (!m_HasTimers || index >= m_TimerFrame.size()) return;
    GlTimerScope& s = m_TimerFrame[index];
    s.end = AcquireTimerQuery();
    glQueryCounterEXT(s.end, GL_TIMESTAMP_EXT);
#endif
}

bool GLES3Device::ReadGpuTimings(std::vector<GpuTiming>& out) {
    if (!m_HasTimers) return false;
#ifndef __EMSCRIPTEN__
    // Закрыть кадр: незакрытые отрезки - без времени.
    m_TimerStack.clear();
    if (!m_TimerFrame.empty()) {
        m_TimerPending.push_back(std::move(m_TimerFrame));
        m_TimerFrame.clear();
        glFlush();   // без SwapBuffers (тулы, тесты) метки иначе не дойдут до GPU
    }
    auto release = [&](std::vector<GlTimerScope>& frame) {
        for (auto& s : frame) {
            m_TimerPool.push_back(s.begin);
            if (s.end) m_TimerPool.push_back(s.end);
        }
    };
    bool got = false;
    while (!m_TimerPending.empty()) {
        auto& frame = m_TimerPending.front();
        // Готов ли кадр: последняя метка (конец самого позднего отрезка) пришла.
        GLuint last = 0;
        for (const auto& s : frame) last = s.end ? s.end : last;
        GLuint ready = 1;
        if (last) glGetQueryObjectuiv(last, GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) break;
        GLint disjoint = 0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
        if (!disjoint) {
            out.clear();
            for (const auto& s : frame) {
                if (!s.end) continue;
                GLuint64 a = 0, b = 0;
                glGetQueryObjectui64vEXT(s.begin, GL_QUERY_RESULT, &a);
                glGetQueryObjectui64vEXT(s.end, GL_QUERY_RESULT, &b);
                out.push_back({ s.name, s.depth, b >= a ? double(b - a) * 1e-6 : 0.0 });
            }
            got = true;
        }
        release(frame);
        m_TimerPending.erase(m_TimerPending.begin());
    }
    while (m_TimerPending.size() > 4) {          // GPU сильно отстал - старые кадры не ждём
        release(m_TimerPending.front());
        m_TimerPending.erase(m_TimerPending.begin());
    }
    return got;
#else
    (void)out;
    return false;
#endif
}

} // namespace Fire2D::RHI
