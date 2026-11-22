#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Math/Math.h"

#include <algorithm>
#include <cmath>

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

    // Default material - общий кэшированный Line built-in (alpha-blend живёт
    // в .shader-файле).
    if (!m_DefaultMaterial) {
        auto shader = BuiltinShaders::Line();
        if (!shader) {
            FIRE2D_ERROR("LineBatch: built-in Line shader unavailable");
            return;
        }
        m_DefaultMaterial = std::make_shared<Material>(shader);
    }
    if (!m_Material) m_Material = m_DefaultMaterial;

    {
        RHI::BufferDesc vb{};
        vb.usage       = RHI::BufferUsage::Vertex;
        vb.access      = RHI::BufferAccess::Dynamic;
        vb.size        = m_VertCPU.size() * sizeof(Vertex);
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
    // Restore default material at batch start - каждый Begin начинается с известного.
    m_Material  = m_DefaultMaterial;
}

void LineBatch::SetMaterial(std::shared_ptr<Material> material) {
    EnsureInitialized();
    auto target = material ? std::move(material) : m_DefaultMaterial;
    if (target.get() == m_Material.get()) return;
    // Material change → flush текущее накопленное под старым материалом.
    if (m_LineCount > 0) Flush();
    m_Material = std::move(target);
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

    // Отложенный батч может накопить больше, чем вмещает GPU-буфер, - кусками.
    const uint32_t passes = m_Material->PassCount();
    for (uint32_t first = 0; first < m_LineCount; first += m_MaxLines) {
        const uint32_t n = std::min(m_MaxLines, m_LineCount - first);
        m_VB->Update(m_VertCPU.data() + size_t(first) * 4, size_t(n) * 4 * sizeof(Vertex), 0);
        for (uint32_t p = 0; p < passes; ++p) {
            if (!m_Material->IsForwardPass(p)) continue;
            m_Material->ApplyPass(p);
            device->BindVertexBuffer(m_VB.get());
            device->BindIndexBuffer(m_IB.get(), RHI::IndexFormat::UInt16);
            device->DrawIndexed(n * 6);
        }
    }

    m_LineCount = 0;
}

void LineBatch::ReserveLine() {
    if (!m_Deferred) {
        if (m_LineCount >= m_MaxLines) Flush();
        return;
    }
    if (size_t(m_LineCount + 1) * 4 > m_VertCPU.size()) m_VertCPU.resize(m_VertCPU.size() * 2);
}

void LineBatch::AddLine(Vec2 a, Vec2 b, Fire2D::Color color, float thickness) {
    if (!m_InBatch) return;
    EnsureInitialized();
    ReserveLine();

    // Направление и перпендикуляр.
    Vec2 d{ b.x - a.x, b.y - a.y };
    const float len = std::sqrt(d.x*d.x + d.y*d.y);
    if (len < 1e-6f) return; // выродженная линия
    d.x /= len; d.y /= len;
    const float t2 = thickness * 0.5f;
    const Vec2 p{ -d.y * t2, d.x * t2 };  // перпендикуляр × полутолщина

    const Fire2D::Color col = ColorPipeline::ToRender(color);  // GPU-граница
    // Vec2 input API: wrap в Vec3{x,y,0} - z=0 для 2D debug/overlay путей.
    Vertex* v = &m_VertCPU[m_LineCount * 4];
    v[0] = { Vec3{ a.x - p.x, a.y - p.y, 0.0f }, { 0, 0 }, col };
    v[1] = { Vec3{ a.x + p.x, a.y + p.y, 0.0f }, { 0, 1 }, col };
    v[2] = { Vec3{ b.x + p.x, b.y + p.y, 0.0f }, { 1, 1 }, col };
    v[3] = { Vec3{ b.x - p.x, b.y - p.y, 0.0f }, { 1, 0 }, col };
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

// Legacy color-based AddPolyline - delegate в Stroke-overload.
void LineBatch::AddPolyline(const Vec2* pts, size_t count, Fire2D::Color color,
                              float thickness, bool closed,
                              LineJoin join, float miterLimit, int roundSegments)
{
    Stroke s;
    s.color         = color;
    s.endColor      = color;
    s.thickness     = thickness;
    s.join          = join;
    s.miterLimit    = miterLimit;
    s.roundSegments = roundSegments;
    AddPolyline(pts, count, s, closed);
}

void LineBatch::AddPolyline(const Vec2* pts, size_t count, const Stroke& stroke, bool closed)
{
    if (count < 2) return;
    EnsureInitialized();
    if (!m_InBatch) return;

    const float halfT = stroke.thickness * 0.5f;
    if (halfT <= 0.0f) return;

    // --- Material / texture binding ----------------------------------------
    // SetMaterial flush'ит если previous material был другой.
    if (stroke.material) {
        SetMaterial(stroke.material);
    } else {
        SetMaterial(m_DefaultMaterial);
        // Текстура штриха живёт на общем default-материале: накопленное с
        // другой текстурой сбрасывается ДО перепривязки (несколько верёвок с
        // разными текстурами в кадре не смешиваются). Та же текстура - без
        // сброса: Debug::DrawCircle подряд из OnUpdate не должны терять
        // накопленное (сброс до очистки кадра пропадает).
        auto tex = stroke.texture ? stroke.texture : Texture::White();
        if (tex.get() != m_DefaultTexture) {
            if (m_LineCount > 0) Flush();
            m_DefaultMaterial->SetTexture("_MainTex", tex, 0);
            m_DefaultTexture = tex.get();
        }
    }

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

    // --- Arc-length per vertex (для gradient + tile UV) --------------------
    // closed: arc[0..count] (count+1 entries, последняя = total perimeter)
    // open:   arc[0..count-1]
    std::vector<float> arc(count + (closed ? 1 : 0));
    arc[0] = 0.0f;
    for (size_t i = 1; i < count; ++i) {
        const float dx = pts[i].x - pts[i - 1].x;
        const float dy = pts[i].y - pts[i - 1].y;
        arc[i] = arc[i - 1] + std::sqrt(dx * dx + dy * dy);
    }
    if (closed) {
        const float dx = pts[0].x - pts[count - 1].x;
        const float dy = pts[0].y - pts[count - 1].y;
        arc[count] = arc[count - 1] + std::sqrt(dx * dx + dy * dy);
    }
    const float totalLen = arc.back();
    const float gradScale = totalLen > 1e-6f ? (1.0f / totalLen) : 0.0f;
    const float uScale    = stroke.tileLength > 1e-6f
        ? (1.0f / stroke.tileLength) : gradScale;

    // Per-vertex color (gradient) + U-coord (tile or stretch).
    // Единственный источник per-vertex цвета polyline (сегменты + joins) -
    // линеаризуем результат gradient-lerp'а на GPU-границе. Сам lerp в sRGB
    // (consistent с tween/particle - convert-at-boundary). Toggle OFF → no-op.
    auto vertColor = [&](size_t arcIdx) -> Fire2D::Color {
        const float t = arc[arcIdx] * gradScale;
        return ColorPipeline::ToRender(Fire2D::Color::Lerp(stroke.color, stroke.endColor, t));
    };
    auto vertU = [&](size_t arcIdx) -> float {
        return arc[arcIdx] * uScale;
    };

    // Miter offset @ corner. Length halfT/sin(θ/2), clamped к miterLimit*halfT.
    auto miterOffset = [&](Vec2 nIn, Vec2 nOut) -> Vec2 {
        Vec2 sum{ nIn.x + nOut.x, nIn.y + nOut.y };
        const float sumLen2 = sum.x * sum.x + sum.y * sum.y;
        if (sumLen2 < 1e-12f) return { nIn.x * halfT, nIn.y * halfT };
        const float sumLen = std::sqrt(sumLen2);
        const Vec2 dir{ sum.x / sumLen, sum.y / sumLen };
        const float d = dir.x * nIn.x + dir.y * nIn.y;
        if (d < 1e-6f) return { nIn.x * halfT, nIn.y * halfT };
        float len = halfT / d;
        const float maxLen = stroke.miterLimit * halfT;
        if (len > maxLen) len = maxLen;
        return { dir.x * len, dir.y * len };
    };

    auto offsetStart = [&](size_t v, size_t segIdx) -> Vec2 {
        const bool hasPrev = closed || v > 0;
        if (!hasPrev) return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
        const size_t prev = (segIdx + segCount - 1) % segCount;
        if (stroke.join == LineJoin::Miter) {
            return miterOffset(segs[prev].normal, segs[segIdx].normal);
        }
        return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
    };

    auto offsetEnd = [&](size_t v, size_t segIdx) -> Vec2 {
        const bool hasNext = closed || v < count - 1;
        if (!hasNext) return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
        const size_t next = (segIdx + 1) % segCount;
        if (stroke.join == LineJoin::Miter) {
            return miterOffset(segs[segIdx].normal, segs[next].normal);
        }
        return { segs[segIdx].normal.x * halfT, segs[segIdx].normal.y * halfT };
    };

    // --- Emit segment quads -------------------------------------------------
    for (size_t i = 0; i < segCount; ++i) {
        if (!segs[i].valid) continue;
        const size_t va = i;
        const size_t vb = (i + 1) % count;
        const size_t arcA = i;
        const size_t arcB = i + 1;   // safe: arc has count+1 entries for closed, count for open (segCount-1+1 = count-1+1 = count, out-of-bounds!)
        // Wait - open polyline arcB на последнем сегменте = count-1, arc[count-1] OK.
        const Vec2 startOff = offsetStart(va, i);
        const Vec2 endOff   = offsetEnd(vb, i);
        const Vec2 pa = pts[va];
        const Vec2 pb = pts[vb];
        const Fire2D::Color cA = vertColor(arcA);
        const Fire2D::Color cB = vertColor(arcB);
        const float uA = vertU(arcA);
        const float uB = vertU(arcB);

        ReserveLine();
        Vertex* v = &m_VertCPU[m_LineCount * 4];
        v[0] = { Vec3{ pa.x - startOff.x, pa.y - startOff.y, 0.0f }, { uA, 0.0f }, cA };
        v[1] = { Vec3{ pa.x + startOff.x, pa.y + startOff.y, 0.0f }, { uA, 1.0f }, cA };
        v[2] = { Vec3{ pb.x + endOff.x,   pb.y + endOff.y,   0.0f }, { uB, 1.0f }, cB };
        v[3] = { Vec3{ pb.x - endOff.x,   pb.y - endOff.y,   0.0f }, { uB, 0.0f }, cB };
        ++m_LineCount;
    }

    // --- Bevel / Round corner-fillers --------------------------------------
    if (stroke.join == LineJoin::Bevel || stroke.join == LineJoin::Round) {
        for (size_t i = 0; i < count; ++i) {
            if (!closed && (i == 0 || i == count - 1)) continue;

            const size_t prevSeg = (i == 0 ? segCount - 1 : i - 1);
            const size_t nextSeg = i % segCount;
            if (!segs[prevSeg].valid || !segs[nextSeg].valid) continue;

            const float cr = segs[prevSeg].dir.x * segs[nextSeg].dir.y -
                              segs[prevSeg].dir.y * segs[nextSeg].dir.x;
            if (std::fabs(cr) < 1e-6f) continue;

            const float outerSign = cr > 0.0f ? -1.0f : 1.0f;
            const Vec2 P  = pts[i];
            const Vec2 nA = segs[prevSeg].normal;
            const Vec2 nB = segs[nextSeg].normal;
            const Vec2 A{ P.x + outerSign * nA.x * halfT, P.y + outerSign * nA.y * halfT };
            const Vec2 B{ P.x + outerSign * nB.x * halfT, P.y + outerSign * nB.y * halfT };

            const Fire2D::Color cornerC = vertColor(i);
            const float u = vertU(i);

            if (stroke.join == LineJoin::Bevel) {
                ReserveLine();
                Vertex* v = &m_VertCPU[m_LineCount * 4];
                v[0] = { Vec3{ P.x, P.y, 0.0f }, { u, 0.5f }, cornerC };
                v[1] = { Vec3{ A.x, A.y, 0.0f }, { u, 1.0f }, cornerC };
                v[2] = { Vec3{ B.x, B.y, 0.0f }, { u, 0.0f }, cornerC };
                v[3] = { Vec3{ P.x, P.y, 0.0f }, { u, 0.5f }, cornerC };
                ++m_LineCount;
                continue;
            }

            // Round arc fan.
            const float angA = std::atan2(A.y - P.y, A.x - P.x);
            const float angB = std::atan2(B.y - P.y, B.x - P.x);
            float delta = angB - angA;
            while (delta >  Pi) delta -= Tau;
            while (delta < -Pi) delta += Tau;
            const int rs = std::max(2, stroke.roundSegments);
            const float step = delta / static_cast<float>(rs);
            Vec2 prevPt = A;
            for (int s = 1; s <= rs; ++s) {
                const float a = angA + step * static_cast<float>(s);
                const Vec2 curPt{ P.x + std::cos(a) * halfT, P.y + std::sin(a) * halfT };
                ReserveLine();
                Vertex* v = &m_VertCPU[m_LineCount * 4];
                v[0] = { Vec3{ P.x,      P.y,      0.0f }, { u, 0.5f }, cornerC };
                v[1] = { Vec3{ prevPt.x, prevPt.y, 0.0f }, { u, 1.0f }, cornerC };
                v[2] = { Vec3{ curPt.x,  curPt.y,  0.0f }, { u, 0.0f }, cornerC };
                v[3] = { Vec3{ P.x,      P.y,      0.0f }, { u, 0.5f }, cornerC };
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
    const float c = std::cos(2.5f);   // ~143° - отвод лучей стрелки
    const float s = std::sin(2.5f);
    const Vec2 l{ d.x * c - d.y * s, d.x * s + d.y * c };
    const Vec2 r{ d.x * c + d.y * s, -d.x * s + d.y * c };
    AddLine(to, { to.x + l.x * headSize, to.y + l.y * headSize }, color, thickness);
    AddLine(to, { to.x + r.x * headSize, to.y + r.y * headSize }, color, thickness);
}

} // namespace Fire2D::Graphics
