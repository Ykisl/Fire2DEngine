#pragma once

#include "Fire2D/Fire2DExport.h"
#include <string_view>

namespace Fire2D {

enum class LogLevel { Trace, Info, Warn, Error, Off };

FIRE2D_EXPORT void Log(LogLevel level, std::string_view msg);

// Минимальный уровень вывода: сообщения с level < min отбрасываются. Дефолт
// Trace (выводится всё - поведение без изменений). SetLogLevel(LogLevel::Off)
// глушит полностью (headless-тесты, shipping-сборка с собственным логгером).
FIRE2D_EXPORT void     SetLogLevel(LogLevel min);
FIRE2D_EXPORT LogLevel GetLogLevel();

} // namespace Fire2D

#define FIRE2D_INFO(msg)  ::Fire2D::Log(::Fire2D::LogLevel::Info,  msg)
#define FIRE2D_WARN(msg)  ::Fire2D::Log(::Fire2D::LogLevel::Warn,  msg)
#define FIRE2D_ERROR(msg) ::Fire2D::Log(::Fire2D::LogLevel::Error, msg)
