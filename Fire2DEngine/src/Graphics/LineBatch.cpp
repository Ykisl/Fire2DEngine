#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Shading/ShaderAsset.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Math/Math.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Shading {
    extern const std::uint8_t  kShader_Line[];
    extern const std::size_t   kShader_Line_Size;
}

namespace Fire2D::Graphics {
using namespace Math;

LineBatch::LineBatch(uint32_t maxLines)
    : m_MaxLines(std::min<uint32_t>(maxLines, 16383))
{
    m_VertCPU.resize(m_MaxLines * 4);
}

LineBatch::~LineBatch() = default;

void LineBatch::EnsureInitialized() {
    if (m_Initialized) return;

    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("LineBatch: no active render device");
        return;
    }

    // Material — встроенный Line.shader (alpha-blend живёт в .shader-файле).
    if (!m_Material) {
        auto asset = Shading::ParseShaderBinary(
            Shading::kShader_Line, Shading::kShader_Line_Size);
        if (!asset) {
            FIRE2D_ERROR("LineBatch: failed to parse embedded Line shader");
            return;
        }
        auto shader = Shader::FromBinary(*asset);   // layout из reflection
        if (!shader) {
            FIRE2D_ERROR("LineBatch: failed to build pipeline from Line shader");
            return;
        }
        // Material сам подхватит property defaults из reflection шейдера.
        m_Material = std::make_shared<Material>(shader);
    }

    {
        RHI::BufferDesc vb{};
        vb.usage       = RHI::BufferUsage::Vertex;
        vb.access      = RHI::BufferAccess::Dynamic;
        vb.size        = m_VertCPU.size() * sizeof(Vertex2D);
        vb.initialData = nullptr;
        vb.debugName   = "linebatch.vbo";
        m_VB = device->CreateBuffer(vb);
    }

    {
        std::vector<uint16_t> idx(m_MaxLines * 6);
        for (uint32_t i = 0; i < m_MaxLines; ++i) {
            const uint16_t base = (uint16_t)(i * 4);
            idx[i*6 + 0] = base + 0;
            idx[i*6 + 1] = base + 1;
            idx[i*6 + 2] = base + 2;
            idx[i*6 + 3] = base + 0;
            idx[i*6 + 4] = base + 2;
            idx[i*6 + 5] = base + 3;
        }
        RHI::BufferDesc ib{};
        ib.usage       = RHI::BufferUsage::Index;
        ib.access      = RHI::BufferAccess::Static;
        ib.size        = idx.size() * sizeof(uint16_t);
        ib.initialData = idx.data();
        ib.debugName   = "linebatch.ibo";
        m_IB = device->CreateBuffer(ib);
    }

    m_Initialized = true;
}

void LineBatch::Begin() {
    EnsureInitialized();
    m_InBatch   = true;
    m_LineCount = 0;
}

void LineBatch::End() {
    if (!m_InBatch) return;
    Flush();
    m_InBatch = false;
}

void LineBatch::Flush() {
    if (m_LineCount == 0 || !m_Initialized) return;
    auto* device = CurrentDevice();
    if (!device) return;

    const size_t bytes = size_t(m_LineCount) * 4 * sizeof(Vertex2D);
    m_VB->Update(m_VertCPU.data(), bytes, 0);

    const uint32_t passes = m_Material->PassCount();
    for (uint32_t p = 0; p < passes; ++p) {
        m_Material->ApplyPass(p);
        device->BindVertexBuffer(m_VB.get());
        device->BindIndexBuffer(m_IB.get(), RHI::IndexFormat::UInt16);
        device->DrawIndexed(m_LineCount * 6);
    }

    m_LineCount = 0;
}

void LineBatch::AddLine(Vec2 a, Vec2 b, Fire2D::Color color, float thickness) {
    if (!m_InBatch) return;
    EnsureInitialized();
    if (m_LineCount >= m_MaxLines) Flush();

    // Направление и перпендикуляр.
    Vec2 d{ b.x - a.x, b.y - a.y };
    const float len = std::sqrt(d.x*d.x + d.y*d.y);
    if (len < 1e-6f) return; // выродженная линия
    d.x /= len; d.y /= len;
    const float t2 = thickness * 0.5f;
    const Vec2 p{ -d.y * t2, d.x * t2 };  // перпендикуляр × полутолщина

    Vertex2D* v = &m_VertCPU[m_LineCount * 4];
    v[0] = { { a.x - p.x, a.y - p.y }, { 0, 0 }, color };
    v[1] = { { a.x + p.x, a.y + p.y }, { 0, 1 }, color };
    v[2] = { { b.x + p.x, b.y + p.y }, { 1, 1 }, color };
    v[3] = { { b.x - p.x, b.y - p.y }, { 1, 0 }, color };
    ++m_LineCount;
}

void LineBatch::AddRay(Vec2 origin, Vec2 direction, float length, Fire2D::Color color, float thickness) {
    const float dl = std::sqrt(direction.x*direction.x + direction.y*direction.y);
    if (dl < 1e-6f) return;
    const Vec2 dn{ direction.x / dl, direction.y / dl };
    AddLine(origin, { origin.x + dn.x * length, origin.y + dn.y * length }, color, thickness);
}

void LineBatch::AddBox(Rect r, Fire2D::Color color, float thickness) {
    const Vec2 pts[4] = {
        { r.Left(),  r.Bottom() },
        { r.Right(), r.Bottom() },
        { r.Right(), r.Top()    },
        { r.Left(),  r.Top()    },
    };
    AddPolyline(pts, 4, color, thickness, /*closed=*/true);
}

void LineBatch::AddOBB(Vec2 center, Vec2 halfSize, float rotation, Fire2D::Color color, float thickness) {
    const float c = std::cos(rotation), s = std::sin(rotation);
    auto rot = [&](Vec2 p) -> Vec2 {
        return { center.x + c*p.x - s*p.y, center.y + s*p.x + c*p.y };
    };
    const Vec2 pts[4] = {
        rot({ -halfSize.x, -halfSize.y }),
        rot({  halfSize.x, -halfSize.y }),
        rot({  halfSize.x,  halfSize.y }),
        rot({ -halfSize.x,  halfSize.y }),
    };
    AddPolyline(pts, 4, color, thickness, /*closed=*/true);
}

void LineBatch::AddCircle(Vec2 center, float radius, Fire2D::Color color, float thickness, int segments) {
    if (segments < 3) segments = 3;
    std::vector<Vec2> pts;
    pts.reserve(static_cast<size_t>(segments));
    const float step = Tau / static_cast<float>(segments);
    for (int i = 0; i < segments; ++i) {
        const float a = step * static_cast<float>(i);
        pts.push_back({ center.x + std::cos(a) * radius,
                         center.y + std::sin(a) * radius });
    }
    AddPolyline(pts.data(), pts.size(), color, thickness, /*closed=*/true);
}

void LineBatch::AddPolyline(const Vec2* pts, size_t count, Fire2D::Color color,
                              float thickness, bool closed,
                              LineJoin join, float miterLimit, int roundSegments)
{
    if (count < 2) return;
    EnsureInitialized();
    if (!m_InBatch) return;

    const float halfT = thickness * 0.5f;
    if (halfT <= 0.0f) return;

    const size_t segCount = closed ? count : count - 1;
    if (segCount < 1) return;

    // Per-segment direction + left-perpendicular normal (rotate +90°).
    struct Seg { Vec2 dir, normal; bool valid; };
    std::vector<Seg> segs;
    segs.reserve(segCount);
    for (size_t i = 0; i < segCount; ++i) {
        const Vec2 a = pts[i];
        const Vec2 b = pts[(i + 1) % count];
        Vec2 d{ b.x - a.x, b.y - a.y };
        const float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len < 1e-6f) { segs.push_back({ {1,0}, {0,1}, false }); continue; }
        d.x /= len; d.y /= len;
        segs.push_back({ d, { -d.y, d.x }, true });
    }

    // Miter offset @ corner между двумя normals. Возвращает offset-vec в
    // direction'е bisector'а длиной halfT/sin(θ/2). Limited при > miterLimit*halfT.
    auto miterOffset = [&](Vec2 nIn, Vec2 nOut) -> Vec2 {
        Vec2 sum{ nIn.x + nOut.x, nIn.y + nOut.y };
        const float sumLen2 = sum.x * sum.x + sum.y * sum.y;
        if (sumLen2 < 1e-12f) {
            // ~180° reversal — no meaningful miter, fallback to one normal.
            return { nIn.x * halfT, nIn.y * halfT };
        }
        const float sumLen = std::sqrt(sumLen2);
        const Vec2 dir{ sum.x / sumLen, sum.y / sumLen };
        const float d = dir.x * nIn.x + dir.y * nIn.y;
        if (d < 1e-6f) return { nIn.x * halfT, nIn.y * halfT };
        float len = halfT / d;
        const float maxLen = miterLimit * halfT;
        if (len > maxLen) len = maxLen;
        return { dir.x * len, dir.y * len };
    };

    // Offset @ start (вертекс v, выходящий segment segIdx). Учитывает join mode.
    auto offsetStart = [&](size_t v, size_t segIdx) -> Vec2 {
        const bool hasPrev = closed || v > 0;
        if (!hasPrev) return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
        const size_t prev = (segIdx + segCount - 1) % segCount;
        if (join == LineJoin::Miter) {
            return miterOffset(segs[prev].normal, segs[segIdx].normal);
        }
        // Bevel / Round — per-segment normal, без shared vertex.
        return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
    };

    auto offsetEnd = [&](size_t v, size_t segIdx) -> Vec2 {
        const bool hasNext = closed || v < count - 1;
        if (!hasNext) return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
        const size_t next = (segIdx + 1) % segCount;
        if (join == LineJoin::Miter) {
            return miterOffset(segs[segIdx].normal, segs[next].normal);
        }
        return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
    };

    // --- Emit segment quads -------------------------------------------------
    for (size_t i = 0; i < segCount; ++i) {
        if (!segs[i].valid) continue;
        const size_t va = i;
        const size_t vb = (i + 1) % count;
        const Vec2 startOff = offsetStart(va, i);
        const Vec2 endOff   = offsetEnd(vb, i);
        const Vec2 pa = pts[va];
        const Vec2 pb = pts[vb];

        if (m_LineCount >= m_MaxLines) Flush();
        Vertex2D* v = &m_VertCPU[m_LineCount * 4];
        v[0] = { { pa.x - startOff.x, pa.y - startOff.y }, { 0, 0 }, color };
        v[1] = { { pa.x + startOff.x, pa.y + startOff.y }, { 0, 1 }, color };
        v[2] = { { pb.x + endOff.x,   pb.y + endOff.y   }, { 1, 1 }, color };
        v[3] = { { pb.x - endOff.x,   pb.y - endOff.y   }, { 1, 0 }, color };
        ++m_LineCount;
    }

    // --- Bevel / Round corner-fillers --------------------------------------
    // Заполняют OUTER gap между двумя per-segment quad'ами. INNER side имеет
    // overlap (для alpha-blend visible — используй Miter если нужна clean alpha).
    if (join == LineJoin::Bevel || join == LineJoin::Round) {
        for (size_t i = 0; i < count; ++i) {
            // Endpoint vertex'ы open polyline'а — без corner.
            if (!closed && (i == 0 || i == count - 1)) continue;

            const size_t prevSeg = (i == 0 ? segCount - 1 : i - 1);
            const size_t nextSeg = i % segCount;
            if (!segs[prevSeg].valid || !segs[nextSeg].valid) continue;

            // Determine turn direction via 2D cross product (sign).
            const float cr = segs[prevSeg].dir.x * segs[nextSeg].dir.y -
                              segs[prevSeg].dir.y * segs[nextSeg].dir.x;
            if (std::fabs(cr) < 1e-6f) continue;   // straight, no corner

            // turnLeft (cr>0) → outer = right side (-n); turnRight (cr<0) → outer = left side (+n).
            const float outerSign = cr > 0.0f ? -1.0f : 1.0f;

            const Vec2 P  = pts[i];
            const Vec2 nA = segs[prevSeg].normal;
            const Vec2 nB = segs[nextSeg].normal;
            const Vec2 A{ P.x + outerSign * nA.x * halfT, P.y + outerSign * nA.y * halfT };
            const Vec2 B{ P.x + outerSign * nB.x * halfT, P.y + outerSign * nB.y * halfT };

            if (join == LineJoin::Bevel) {
                // Single bevel triangle (P, A, B) — emit как degenerate quad
                // (v[3] = v[0] делает tri2 zero-area).
                if (m_LineCount >= m_MaxLines) Flush();
                Vertex2D* v = &m_VertCPU[m_LineCount * 4];
                v[0] = { P, { 0, 0 }, color };
                v[1] = { A, { 0, 1 }, color };
                v[2] = { B, { 1, 1 }, color };
                v[3] = { P, { 0, 0 }, color };
                ++m_LineCount;
                continue;
            }

            // Round — arc fan от A до B вокруг P, radius halfT.
            const float angA = std::atan2(A.y - P.y, A.x - P.x);
            const float angB = std::atan2(B.y - P.y, B.x - P.x);
            float delta = angB - angA;
            // Нормализовать в (-π, π] — берём short arc на outer side.
            while (delta >  Pi) delta -= Tau;
            while (delta < -Pi) delta += Tau;
            const int rs = std::max(2, roundSegments);
            const float step = delta / static_cast<float>(rs);
            Vec2 prevPt = A;
            for (int s = 1; s <= rs; ++s) {
                const float a = angA + step * static_cast<float>(s);
                const Vec2 curPt{ P.x + std::cos(a) * halfT, P.y + std::sin(a) * halfT };
                if (m_LineCount >= m_MaxLines) Flush();
                Vertex2D* v = &m_VertCPU[m_LineCount * 4];
                v[0] = { P,      { 0, 0 }, color };
                v[1] = { prevPt, { 0, 1 }, color };
                v[2] = { curPt,  { 1, 1 }, color };
                v[3] = { P,      { 0, 0 }, color };
                ++m_LineCount;
                prevPt = curPt;
            }
        }
    }
}

void LineBatch::AddArrow(Vec2 from, Vec2 to, Fire2D::Color color, float thickness) {
    AddLine(from, to, color, thickness);
    Vec2 d{ to.x - from.x, to.y - from.y };
    const float len = std::sqrt(d.x*d.x + d.y*d.y);
    if (len < 1e-6f) return;
    d.x /= len; d.y /= len;
    const float headSize = std::min(len * 0.3f, thickness * 6.0f);
    const float c = std::cos(2.5f);   // ~143° — отвод лучей стрелки
    const float s = std::sin(2.5f);
    const Vec2 l{ d.x * c - d.y * s, d.x * s + d.y * c };
    const Vec2 r{ d.x * c + d.y * s, -d.x * s + d.y * c };
    AddLine(to, { to.x + l.x * headSize, to.y + l.y * headSize }, color, thickness);
    AddLine(to, { to.x + r.x * headSize, to.y + r.y * headSize }, color, thickness);
}

} // namespace Fire2D::Graphics
