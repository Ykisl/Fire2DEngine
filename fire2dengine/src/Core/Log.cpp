#include "Fire2D/Core/Log.h"
#include <cstdio>
#ifdef __ANDROID__
    #include <android/log.h>
#endif

namespace Fire2D {

namespace { LogLevel g_MinLevel = LogLevel::Trace; }

void     SetLogLevel(LogLevel min) { g_MinLevel = min; }
LogLevel GetLogLevel()             { return g_MinLevel; }

void Log(LogLevel level, std::string_view msg) {
    if (level < g_MinLevel) return;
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
    __android_log_print(priority, "Fire2D", "[%s] %.*s", tag, (int)msg.size(), msg.data());
#else
    std::fprintf(stdout, "[Fire2D][%s] %.*s\n", tag, (int)msg.size(), msg.data());
    std::fflush(stdout);
#endif
}

} // namespace Fire2D
