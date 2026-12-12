#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LineJoin.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include <string_view>
#include <source_location>

namespace Fire2D::Graphics { class LineBatch; }

// Debug - immediate-mode рисование из любого места кода.
// Все вызовы аккумулируются в LineBatch текущей сцены и рисуются поверх
// всего остального в конце кадра (последняя фаза Scene::Render).
// Не требуют Begin/End - просто вызывай из OnUpdate, OnLateUpdate, Renderer::
// Render, где угодно внутри кадра.
//
// Каждая линия живёт ОДИН кадр. На следующий кадр буфер очищается.
//
// Пример:
//   void Player::OnUpdate(float dt) {
//       // ... логика ...
//       Debug::DrawCircle(transform.position(), 0.5f, {1,1,0,1});
//       Debug::DrawRay(pos, velocity, 1.0f, {0,1,0,1});
//   }
namespace Fire2D::Debug {
using namespace Math;

// Game diagnostics work outside a render frame, including on worker threads.
FIRE2D_EXPORT void Log(std::string_view message, std::source_location at = std::source_location::current());
FIRE2D_EXPORT void LogWarning(std::string_view message, std::source_location at = std::source_location::current());
FIRE2D_EXPORT void LogError(std::string_view message, std::source_location at = std::source_location::current());

FIRE2D_EXPORT Graphics::LineBatch* Current();
FIRE2D_EXPORT void                 SetCurrent(Graphics::LineBatch* batch);

// --- API ------------------------------------------------------------------
FIRE2D_EXPORT void DrawLine   (Vec2 a, Vec2 b, Fire2D::Color color = Fire2D::Color::White(), float thickness = 0.03f);
FIRE2D_EXPORT void DrawRay    (Vec2 origin, Vec2 direction, float length, Fire2D::Color color = Fire2D::Color::Yellow(), float thickness = 0.03f);
FIRE2D_EXPORT void DrawBox    (Rect r, Fire2D::Color color = Fire2D::Color::Green(), float thickness = 0.03f);
FIRE2D_EXPORT void DrawOBB    (Vec2 center, Vec2 halfSize, float rotation, Fire2D::Color color = Fire2D::Color::Green(), float thickness = 0.03f);
FIRE2D_EXPORT void DrawCircle (Vec2 center, float radius, Fire2D::Color color = Fire2D::Color::Cyan(), float thickness = 0.03f, int segments = 24);
FIRE2D_EXPORT void DrawArrow  (Vec2 from, Vec2 to, Fire2D::Color color = { 1.0f, 0.5f, 0.0f, 1.0f }, float thickness = 0.03f);
FIRE2D_EXPORT void DrawCross  (Vec2 center, float size = 0.2f, Fire2D::Color color = Fire2D::Color::Red(), float thickness = 0.03f); // +

// Polyline с corner joins - для terrain'а, debug-полигонов, любых ломаных.
// Закрытая ломаная (closed=true) - outline. Join: Miter (smooth) / Bevel
// (flat) / Round (arc).
FIRE2D_EXPORT void DrawPolyline(const Vec2* points, size_t count,
                                 Fire2D::Color color = Fire2D::Color::White(),
                                 float thickness = 0.03f,
                                 bool closed = false,
                                 Graphics::LineJoin join = Graphics::LineJoin::Miter,
                                 float miterLimit = 10.0f,
                                 int roundSegments = 6);

} // namespace Fire2D::Debug
