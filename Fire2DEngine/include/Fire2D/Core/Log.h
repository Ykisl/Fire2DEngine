#pragma once

#include "Fire2D/Fire2DExport.h"
#include <string_view>

namespace Fire2D {

enum class LogLevel { Trace, Info, Warn, Error };

FIRE2D_EXPORT void Log(LogLevel level, std::string_view msg);

} // namespace Fire2D

#define FIRE2D_INFO(msg)  ::Fire2D::Log(::Fire2D::LogLevel::Info,  msg)
#define FIRE2D_WARN(msg)  ::Fire2D::Log(::Fire2D::LogLevel::Warn,  msg)
#define FIRE2D_ERROR(msg) ::Fire2D::Log(::Fire2D::LogLevel::Error, msg)
