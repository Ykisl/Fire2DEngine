#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"

namespace Fire2D::Graphics { class LineBatch; }

// Debug — immediate-mode рисование из любого места кода.
// Все вызовы аккумулируются в LineBatch текущей сцены и рисуются поверх
// всего остального в конце кадра (последняя фаза Scene::Render).
// Не требуют Begin/End — просто вызывай из OnUpdate, OnRender, где угодно.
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

FIRE2D_EXPORT Graphics::LineBatch* Current();
FIRE2D_EXPORT void                 SetCurrent(Graphics::LineBatch* batch);

// --- API ------------------------------------------------------------------
FIRE2D_EXPORT void DrawLine   (Vec2 a, Vec2 b, Vec4 color = {1,1,1,1}, float thickness = 0.03f);
FIRE2D_EXPORT void DrawRay    (Vec2 origin, Vec2 direction, float length, Vec4 color = {1,1,0,1}, float thickness = 0.03f);
FIRE2D_EXPORT void DrawBox    (Rect r, Vec4 color = {0,1,0,1}, float thickness = 0.03f);
FIRE2D_EXPORT void DrawOBB    (Vec2 center, Vec2 halfSize, float rotation, Vec4 color = {0,1,0,1}, float thickness = 0.03f);
FIRE2D_EXPORT void DrawCircle (Vec2 center, float radius, Vec4 color = {0,1,1,1}, float thickness = 0.03f, int segments = 24);
FIRE2D_EXPORT void DrawArrow  (Vec2 from, Vec2 to, Vec4 color = {1,0.5f,0,1}, float thickness = 0.03f);
FIRE2D_EXPORT void DrawCross  (Vec2 center, float size = 0.2f, Vec4 color = {1,0,0,1}, float thickness = 0.03f); // +

} // namespace Fire2D::Debug
