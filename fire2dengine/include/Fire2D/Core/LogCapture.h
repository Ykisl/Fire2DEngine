#pragma once
#include "Fire2D/Core/Log.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>

namespace Fire2D {

// Source and severity are independent. The original Log(level, message)
// entry point remains the engine channel.
enum class LogChannel { Engine, Editor, Game };
FIRE2D_EXPORT void WriteLog(LogChannel channel, LogLevel level, std::string_view message,
                            std::string_view file = {}, std::uint32_t line = 0);

struct LogRecord {
    LogChannel channel;
    LogLevel level;
    std::string message;
    std::size_t count = 1;
    // Own the filename: the originating gameplay module can be unloaded before Drain().
    std::string file;
    std::uint32_t line = 0;
};

// A scoped, bounded subscriber. Producers never call UI or client code.
// Drain on the consumer thread. Oldest records are evicted on overflow.
class FIRE2D_EXPORT LogCapture {
public:
    explicit LogCapture(std::size_t capacity = 512);
    ~LogCapture();
    LogCapture(const LogCapture&) = delete;
    LogCapture& operator=(const LogCapture&) = delete;
    std::deque<LogRecord> Drain();
private:
    friend void WriteLog(LogChannel, LogLevel, std::string_view, std::string_view, std::uint32_t);
    std::size_t m_Capacity;
    std::deque<LogRecord> m_Records;
};

} // namespace Fire2D
