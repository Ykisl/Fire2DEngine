#include "Fire2D/Core/LogCapture.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>
#include <cstdio>
#ifdef __ANDROID__
    #include <android/log.h>
#endif

namespace Fire2D {

namespace {
std::atomic<LogLevel> g_MinLevel{LogLevel::Trace};
std::atomic_size_t g_CaptureCount{0};
struct Subscribers {
    std::mutex mutex;
    std::vector<LogCapture*> sinks;
};
Subscribers& Captures() {
    static Subscribers value;
    return value;
}
}

LogCapture::LogCapture(std::size_t capacity) : m_Capacity(capacity) {
    auto& captures = Captures();
    std::lock_guard lock(captures.mutex);
    captures.sinks.push_back(this);
    ++g_CaptureCount;
}

LogCapture::~LogCapture() {
    auto& captures = Captures();
    std::lock_guard lock(captures.mutex);
    std::erase(captures.sinks, this);
    --g_CaptureCount;
}

std::deque<LogRecord> LogCapture::Drain() {
    std::deque<LogRecord> result;
    std::lock_guard lock(Captures().mutex);
    result.swap(m_Records);
    return result;
}

void     SetLogLevel(LogLevel min) { g_MinLevel = min; }
LogLevel GetLogLevel()             { return g_MinLevel; }

void Log(LogLevel level, std::string_view msg) {
    WriteLog(LogChannel::Engine, level, msg);
}

void WriteLog(LogChannel channel, LogLevel level, std::string_view msg,
              std::string_view file, std::uint32_t line) {
    if (level < GetLogLevel() || level == LogLevel::Off) return;
    if (g_CaptureCount.load(std::memory_order_relaxed)) {
        auto& captures = Captures();
        std::lock_guard lock(captures.mutex);
        for (auto* capture : captures.sinks) {
            if (!capture->m_Capacity) continue;
            auto& queue = capture->m_Records;
            if (!queue.empty() && queue.back().level == level && queue.back().channel == channel &&
                queue.back().line == line && queue.back().file == file && queue.back().message == msg) {
                ++queue.back().count;
            } else {
                if (queue.size() == capture->m_Capacity) queue.pop_front();
                queue.push_back({channel, level, std::string(msg), 1, std::string(file), line});
            }
        }
    }
    const char* source = channel == LogChannel::Game ? "Game" :
                         channel == LogChannel::Editor ? "Editor" : "Fire2D";
    const char* tag = "INFO";
    switch (level) {
        case LogLevel::Trace: tag = "TRACE"; break;
        case LogLevel::Info:  tag = "INFO";  break;
        case LogLevel::Warn:  tag = "WARN";  break;
        case LogLevel::Error: tag = "ERROR"; break;
        case LogLevel::Off:   return;
    }
#ifdef __ANDROID__
    android_LogPriority priority = ANDROID_LOG_INFO;
    switch (level) {
        case LogLevel::Trace: priority = ANDROID_LOG_VERBOSE; break;
        case LogLevel::Info:  priority = ANDROID_LOG_INFO; break;
        case LogLevel::Warn:  priority = ANDROID_LOG_WARN; break;
        case LogLevel::Error: priority = ANDROID_LOG_ERROR; break;
        case LogLevel::Off:   return;
    }
    __android_log_print(priority, source, "[%s] %.*s", tag, (int)msg.size(), msg.data());
#else
    std::fprintf(stdout, "[%s][%s] %.*s\n", source, tag, (int)msg.size(), msg.data());
    std::fflush(stdout);
#endif
}

} // namespace Fire2D
