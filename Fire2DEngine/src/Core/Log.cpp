#include "Fire2D/Core/Log.h"
#include <cstdio>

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
    std::fprintf(stdout, "[Fire2D][%s] %.*s\n", tag, (int)msg.size(), msg.data());
    std::fflush(stdout);
}

} // namespace Fire2D
