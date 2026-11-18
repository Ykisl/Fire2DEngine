#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LineJoin.h"
#include "Fire2D/Graphics/Stroke.h"
#include "Fire2D/Graphics/Vertex.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/RHI/IBuffer.h"

#include <memory>
#include <vector>

namespace Fire2D::Graphics {
using namespace Math;

class Material;

// LineBatch - батчер линейных примитивов (lines) как thin-quads.
// Каждая линия = 2 треугольника (4 вершины, 6 индексов). Один draw call
// на Flush(). u_ViewProj берётся из MainCamera автоматически.
//
// Использование:
//   batch.Begin();
//   batch.AddLine({0,0}, {5,0}, {1,0,0,1}, 0.05f);
//   batch.AddCircle({3,3}, 1.0f, {0,1,0,1}, 0.03f);
//   batch.End();
class FIRE2D_EXPORT LineBatch {
public:
    explicit LineBatch(uint32_t maxLines = 4096);
    ~LineBatch();

    LineBatch(const LineBatch&)            = delete;
    LineBatch& operator=(const LineBatch&) = delete;

    void Begin();
    void End();       // flush + завершение кадра

    // --- Примитивы --------------------------------------------------------
    void AddLine(Vec2 a, Vec2 b, Fire2D::Color color, float thickness = 0.03f);

    // Луч из origin с заданной длиной.
    void AddRay(Vec2 origin, Vec2 direction, float length, Fire2D::Color color, float thickness = 0.03f);

    // AABB-прямоугольник (4 линии).
    void AddBox(Rect r, Fire2D::Color color, float thickness = 0.03f);

    // Повёрнутый OBB (центр, полуразмер, rotation в радианах).
    void AddOBB(Vec2 center, Vec2 halfSize, float rotation, Fire2D::Color color, float thickness = 0.03f);

    // Окружность через polyline (больше segments - плавнее).
    void AddCircle(Vec2 center, float radius, Fire2D::Color color, float thickness = 0.03f, int segments = 24);

    // Ломаная из точек с честными corner join'ами. closed - замкнуть.
    //
    // Join mode определяет как обрабатываются interior vertex'ы:
    //   - Miter: vertex выезжает в intersection двух offset edges. miterLimit
    //     clamp'ит spike'и на острых углах (default 10 ≈ ~11° минимальный угол).
    //   - Bevel: flat cut, заливается triangle'ом на outer side.
    //   - Round: arc fan. Самое плавное; кратно дороже по triangle count.
    //
    // Endpoint'ы для closed=false рисуются flat (без round cap). Round cap
    // пока не support'ится.
    void AddPolyline(const Vec2* points, size_t count, Fire2D::Color color,
                     float thickness = 0.03f, bool closed = false,
                     LineJoin join = LineJoin::Miter,
                     float miterLimit = 10.0f,
                     int roundSegments = 6);

    // Полная Stroke-overload: поддерживает texture/material/tileLength/gradient.
    // Если stroke.material != null - устанавливается через SetMaterial (flush).
    // Иначе если stroke.texture != null - default material + texture override
    // (тоже flush). Per-vertex color интерполируется stroke.color → stroke.endColor
    // вдоль длины. UV.U = arcLength / tileLength (tileLength>0) или нормализованный
    // 0..1 (tileLength=0, stretch).
    void AddPolyline(const Vec2* points, size_t count, const Stroke& stroke,
                     bool closed = false);

    // Заменить активный material. nullptr → restore default Line shader.
    // Триггерит Flush если differs от текущего. Caller обязан pre-bind
    // нужные uniforms / textures на своём material'е.
    void SetMaterial(std::shared_ptr<Material> material);
    // Default Line shader material (для restore через SetMaterial(default)).
    std::shared_ptr<Material> DefaultMaterial() const { return m_DefaultMaterial; }

    // Стрелка (line + треугольник на конце).
    void AddArrow(Vec2 from, Vec2 to, Fire2D::Color color, float thickness = 0.03f);

    std::size_t LineCount() const { return m_LineCount; }

    // Отложенный батч: копится ВНЕ рендер-прохода (Debug:: из OnUpdate - до
    // очистки кадра), рисуется одним End() в конце. Переполнение не сбрасывает
    // на GPU (сброшенное до очистки пропало бы), а растит CPU-буфер; End
    // рисует кусками по maxLines. Смена материала/текстуры в нём по-прежнему
    // сбрасывает - Debug:: рисует одним материалом.
    void SetDeferred(bool deferred) { m_Deferred = deferred; }

private:
    void EnsureInitialized();
    void Flush();
    // Место под ещё одну линию: сброс (обычный батч) или рост буфера (отложенный).
    void ReserveLine();

    uint32_t m_MaxLines;
    uint32_t m_LineCount = 0;
    bool     m_Initialized = false;
    bool     m_InBatch     = false;
    bool     m_Deferred    = false;

    std::vector<Vertex>        m_VertCPU;   // 4 вершины на линию (z=0 по умолчанию)
    std::shared_ptr<Material>    m_DefaultMaterial; // built-in Line shader
    std::shared_ptr<Material>    m_Material;        // current active (default or user-set)
    const Texture*               m_DefaultTexture = nullptr;   // _MainTex на m_DefaultMaterial
    std::unique_ptr<RHI::IBuffer> m_VB;
    std::unique_ptr<RHI::IBuffer> m_IB;
};

} // namespace Fire2D::Graphics
