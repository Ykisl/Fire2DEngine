#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Core/LogCapture.h"
#include "Fire2D/Graphics/LineBatch.h"

namespace Fire2D::Debug {
using namespace Math;

namespace {
    Graphics::LineBatch* s_Current = nullptr;
}

void Log(std::string_view message, std::source_location at) {
    WriteLog(LogChannel::Game, LogLevel::Info, message, at.file_name(), at.line());
}
void LogWarning(std::string_view message, std::source_location at) {
    WriteLog(LogChannel::Game, LogLevel::Warn, message, at.file_name(), at.line());
}
void LogError(std::string_view message, std::source_location at) {
    WriteLog(LogChannel::Game, LogLevel::Error, message, at.file_name(), at.line());
}

Graphics::LineBatch* Current()                       { return s_Current; }
void                 SetCurrent(Graphics::LineBatch* b) { s_Current = b; }

void DrawLine(Vec2 a, Vec2 b, Fire2D::Color color, float thickness) {
    if (s_Current) s_Current->AddLine(a, b, color, thickness);
}

void DrawRay(Vec2 origin, Vec2 direction, float length, Fire2D::Color color, float thickness) {
    if (s_Current) s_Current->AddRay(origin, direction, length, color, thickness);
}

void DrawBox(Rect r, Fire2D::Color color, float thickness) {
    if (s_Current) s_Current->AddBox(r, color, thickness);
}

void DrawOBB(Vec2 center, Vec2 halfSize, float rotation, Fire2D::Color color, float thickness) {
    if (s_Current) s_Current->AddOBB(center, halfSize, rotation, color, thickness);
}

void DrawCircle(Vec2 center, float radius, Fire2D::Color color, float thickness, int segments) {
    if (s_Current) s_Current->AddCircle(center, radius, color, thickness, segments);
}

void DrawArrow(Vec2 from, Vec2 to, Fire2D::Color color, float thickness) {
    if (s_Current) s_Current->AddArrow(from, to, color, thickness);
}

void DrawCross(Vec2 center, float size, Fire2D::Color color, float thickness) {
    const float h = size * 0.5f;
    if (!s_Current) return;
    s_Current->AddLine({ center.x - h, center.y }, { center.x + h, center.y }, color, thickness);
    s_Current->AddLine({ center.x, center.y - h }, { center.x, center.y + h }, color, thickness);
}

void DrawPolyline(const Vec2* pts, size_t count, Fire2D::Color color,
                   float thickness, bool closed,
                   Graphics::LineJoin join, float miterLimit, int roundSegments)
{
    if (s_Current) s_Current->AddPolyline(pts, count, color, thickness, closed,
                                            join, miterLimit, roundSegments);
}

} // namespace Fire2D::Debug
