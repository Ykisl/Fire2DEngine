#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Math/Math.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Graphics {
using namespace Math;

namespace {

constexpr const char* kLineVS = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;   // ignored
layout(location = 2) in vec4 a_Color;
uniform mat4 u_ViewProj;
out vec4 v_Color;
void main() {
    v_Color = a_Color;
    gl_Position = u_ViewProj * vec4(a_Pos, 0.0, 1.0);
}
)";

constexpr const char* kLineFS = R"(#version 300 es
precision mediump float;
in  vec4 v_Color;
out vec4 o_Color;
void main() { o_Color = v_Color; }
)";

} // namespace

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

    // Material — alpha-blending + простой color-shader.
    if (!m_Material) {
        RHI::RenderState state{};
        state.blend.enabled  = true;
        state.blend.srcColor = RHI::BlendFactor::SrcAlpha;
        state.blend.dstColor = RHI::BlendFactor::OneMinusSrcAlpha;
        state.blend.srcAlpha = RHI::BlendFactor::One;
        state.blend.dstAlpha = RHI::BlendFactor::OneMinusSrcAlpha;

        auto shader = Shader::FromSource(
            kLineVS, kLineFS,
            StandardVertex2DLayout(),
            state, "line");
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

    m_Material->Apply();

    const size_t bytes = size_t(m_LineCount) * 4 * sizeof(Vertex2D);
    m_VB->Update(m_VertCPU.data(), bytes, 0);

    device->BindVertexBuffer(m_VB.get());
    device->BindIndexBuffer(m_IB.get(), RHI::IndexFormat::UInt16);
    device->DrawIndexed(m_LineCount * 6);

    m_LineCount = 0;
}

void LineBatch::AddLine(Vec2 a, Vec2 b, Vec4 color, float thickness) {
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

void LineBatch::AddRay(Vec2 origin, Vec2 direction, float length, Vec4 color, float thickness) {
    const float dl = std::sqrt(direction.x*direction.x + direction.y*direction.y);
    if (dl < 1e-6f) return;
    const Vec2 dn{ direction.x / dl, direction.y / dl };
    AddLine(origin, { origin.x + dn.x * length, origin.y + dn.y * length }, color, thickness);
}

void LineBatch::AddBox(Rect r, Vec4 color, float thickness) {
    const Vec2 bl{ r.Left(),  r.Bottom() };
    const Vec2 br{ r.Right(), r.Bottom() };
    const Vec2 tr{ r.Right(), r.Top()    };
    const Vec2 tl{ r.Left(),  r.Top()    };
    AddLine(bl, br, color, thickness);
    AddLine(br, tr, color, thickness);
    AddLine(tr, tl, color, thickness);
    AddLine(tl, bl, color, thickness);
}

void LineBatch::AddOBB(Vec2 center, Vec2 halfSize, float rotation, Vec4 color, float thickness) {
    const float c = std::cos(rotation), s = std::sin(rotation);
    auto rot = [&](Vec2 p) -> Vec2 {
        return { center.x + c*p.x - s*p.y, center.y + s*p.x + c*p.y };
    };
    const Vec2 bl = rot({ -halfSize.x, -halfSize.y });
    const Vec2 br = rot({  halfSize.x, -halfSize.y });
    const Vec2 tr = rot({  halfSize.x,  halfSize.y });
    const Vec2 tl = rot({ -halfSize.x,  halfSize.y });
    AddLine(bl, br, color, thickness);
    AddLine(br, tr, color, thickness);
    AddLine(tr, tl, color, thickness);
    AddLine(tl, bl, color, thickness);
}

void LineBatch::AddCircle(Vec2 center, float radius, Vec4 color, float thickness, int segments) {
    if (segments < 3) segments = 3;
    const float step = Tau / static_cast<float>(segments);
    Vec2 prev{ center.x + radius, center.y };
    for (int i = 1; i <= segments; ++i) {
        const float a = step * static_cast<float>(i);
        const Vec2 cur{ center.x + std::cos(a) * radius,
                         center.y + std::sin(a) * radius };
        AddLine(prev, cur, color, thickness);
        prev = cur;
    }
}

void LineBatch::AddPolyline(const Vec2* pts, size_t count, Vec4 color, float thickness, bool closed) {
    if (count < 2) return;
    for (size_t i = 0; i + 1 < count; ++i) AddLine(pts[i], pts[i+1], color, thickness);
    if (closed) AddLine(pts[count-1], pts[0], color, thickness);
}

void LineBatch::AddArrow(Vec2 from, Vec2 to, Vec4 color, float thickness) {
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
