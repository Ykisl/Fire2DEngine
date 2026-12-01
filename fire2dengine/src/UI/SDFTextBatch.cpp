#include "Fire2D/UI/SDFTextBatch.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::UI {

SDFTextBatch::SDFTextBatch(std::shared_ptr<Graphics::Material> material,
                           uint32_t maxGlyphsPerBatch)
    : m_Material(std::move(material))
    , m_MaxGlyphs(std::min<uint32_t>(maxGlyphsPerBatch, 16383))
{
    m_VertCPU.resize(m_MaxGlyphs * 4);
}

SDFTextBatch::~SDFTextBatch() = default;

void SDFTextBatch::EnsureInitialized() {
    if (m_Initialized) return;
    auto* device = Graphics::CurrentDevice();
    if (!device || !m_Material) {
        FIRE2D_ERROR("SDFTextBatch: no device / material");
        return;
    }
    m_NeedsVFlip = device->IsYFlipped();

    {
        RHI::BufferDesc vb{};
        vb.usage       = RHI::BufferUsage::Vertex;
        vb.access      = RHI::BufferAccess::Dynamic;
        vb.size        = m_VertCPU.size() * sizeof(VertexSDFText);
        vb.initialData = nullptr;
        vb.debugName   = "sdftextbatch.vbo";
        m_VB = device->CreateBuffer(vb);
    }
    {
        std::vector<uint16_t> idx(m_MaxGlyphs * 6);
        for (uint32_t i = 0; i < m_MaxGlyphs; ++i) {
            const uint16_t base = (uint16_t)(i * 4);
            idx[i * 6 + 0] = base + 0;
            idx[i * 6 + 1] = base + 1;
            idx[i * 6 + 2] = base + 2;
            idx[i * 6 + 3] = base + 0;
            idx[i * 6 + 4] = base + 2;
            idx[i * 6 + 5] = base + 3;
        }
        RHI::BufferDesc ib{};
        ib.usage       = RHI::BufferUsage::Index;
        ib.access      = RHI::BufferAccess::Static;
        ib.size        = idx.size() * sizeof(uint16_t);
        ib.initialData = idx.data();
        ib.debugName   = "sdftextbatch.ibo";
        m_IB = device->CreateBuffer(ib);
    }

    m_Initialized = true;
}

void SDFTextBatch::Begin() {
    EnsureInitialized();
    m_InBatch    = true;
    m_Count      = 0;
    m_CurTexture = nullptr;
}

void SDFTextBatch::End() {
    if (!m_InBatch) return;
    Flush();
    m_InBatch = false;
}

void SDFTextBatch::Flush() {
    if (m_Count == 0 || !m_Initialized) return;
    auto* device = Graphics::CurrentDevice();
    if (!device) return;

    if (m_CurTexture) {
        m_Material->SetTexture("_MainTex", m_CurTexture, 0);
    }

    const size_t bytes = (size_t)m_Count * 4 * sizeof(VertexSDFText);
    m_VB->Update(m_VertCPU.data(), bytes, 0);

    const uint32_t passes = m_Material->PassCount();
    for (uint32_t p = 0; p < passes; ++p) {
        if (!m_Material->IsForwardPass(p)) continue;
        m_Material->ApplyPass(p);
        device->BindVertexBuffer(m_VB.get());
        device->BindIndexBuffer(m_IB.get(), RHI::IndexFormat::UInt16);
        device->DrawIndexed(m_Count * 6);
    }

    m_Count = 0;
    m_CurTexture = nullptr; // явный сброс - иначе следующий Draw не обновит binding
}

void SDFTextBatch::Draw(const SDFTextQuad& q) {
    if (!m_InBatch) return;
    EnsureInitialized();

    if ((m_CurTexture && m_CurTexture != q.texture) || m_Count >= m_MaxGlyphs) {
        Flush();
    }
    if (!m_CurTexture) m_CurTexture = q.texture;

    // Локальные углы относительно pivot (как в SpriteBatch).
    const Math::Vec2 pivot = { q.size.x * q.origin.x, q.size.y * q.origin.y };
    const Math::Vec2 bl = { -pivot.x,             -pivot.y             };
    const Math::Vec2 br = {  q.size.x - pivot.x,  -pivot.y             };
    const Math::Vec2 tr = {  q.size.x - pivot.x,   q.size.y - pivot.y  };
    const Math::Vec2 tl = { -pivot.x,              q.size.y - pivot.y  };

    // Italic: верхние вершины (tr, tl) сдвигаем вправо на italicSkew.
    // Это не геометрический shear (как в matrix), а cheap CPU-приближение.
    const float c = q.rotation != 0.0f ? std::cos(q.rotation) : 1.0f;
    const float s = q.rotation != 0.0f ? std::sin(q.rotation) : 0.0f;
    auto pos = [&](Math::Vec2 p, bool top) {
        if (top) p.x += q.italicSkew;
        return Math::Vec2{ p.x * c - p.y * s + q.position.x, p.x * s + p.y * c + q.position.y };
    };

    // uvRect в top-down V convention (engine-wide). m_NeedsVFlip компенсирует
    // GL flip-on-upload; на Vulkan/D3D/Metal проходит напрямую.
    const float u0 = q.uvRect.x;
    const float u1 = q.uvRect.x + q.uvRect.width;
    float vTop, vBot;
    if (m_NeedsVFlip) {
        vTop = 1.0f - q.uvRect.y;
        vBot = 1.0f - (q.uvRect.y + q.uvRect.height);
    } else {
        vTop = q.uvRect.y;
        vBot = q.uvRect.y + q.uvRect.height;
    }

    // GPU-граница цвета текста. Coverage (.a + SDF smoothstep) НЕ трогаем -
    // линеаризуется только RGB тинта (alpha остаётся как есть в ToRender).
    const Fire2D::Color col = Graphics::ColorPipeline::ToRender(q.color);
    VertexSDFText* v = &m_VertCPU[m_Count * 4];
    v[0] = { pos(bl, false), { u0, vBot }, col, q.weight };
    v[1] = { pos(br, false), { u1, vBot }, col, q.weight };
    v[2] = { pos(tr, true ), { u1, vTop }, col, q.weight };
    v[3] = { pos(tl, true ), { u0, vTop }, col, q.weight };
    ++m_Count;
}

} // namespace Fire2D::UI
