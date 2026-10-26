#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D::Graphics {

Mesh::~Mesh() = default;

std::unique_ptr<Mesh> Mesh::CreateRaw(
    const void* vertexData, size_t vertexBytes, uint32_t vertexCount,
    RHI::BufferAccess access, std::string_view debugName)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Mesh::Create: no active render device "
                     "(create a Fire2D::Application first)");
        return nullptr;
    }
    if (!vertexData || vertexBytes == 0 || vertexCount == 0) {
        FIRE2D_ERROR("Mesh::Create: empty vertices");
        return nullptr;
    }

    RHI::BufferDesc vb{};
    vb.usage       = RHI::BufferUsage::Vertex;
    vb.access      = access;
    vb.size        = vertexBytes;
    vb.initialData = vertexData;
    vb.debugName   = debugName;

    auto vbo = device->CreateBuffer(vb);
    if (!vbo) return nullptr;

    auto m = std::unique_ptr<Mesh>(new Mesh());
    m->m_VB          = std::move(vbo);
    m->m_VertexCount = vertexCount;
    return m;
}

std::unique_ptr<Mesh> Mesh::CreateIndexedRaw(
    const void* vertexData, size_t vertexBytes, uint32_t vertexCount,
    const void* indexData,  size_t indexBytes,  uint32_t indexCount,
    RHI::IndexFormat indexFormat,
    RHI::BufferAccess access, std::string_view debugName)
{
    auto m = CreateRaw(vertexData, vertexBytes, vertexCount, access, debugName);
    if (!m) return nullptr;

    auto* device = CurrentDevice();
    if (!device) return nullptr;

    if (!indexData || indexBytes == 0 || indexCount == 0) {
        FIRE2D_ERROR("Mesh::CreateIndexed: empty indices");
        return nullptr;
    }

    RHI::BufferDesc ib{};
    ib.usage       = RHI::BufferUsage::Index;
    ib.access      = access;
    ib.size        = indexBytes;
    ib.initialData = indexData;
    ib.debugName   = debugName;

    auto ibo = device->CreateBuffer(ib);
    if (!ibo) return nullptr;

    m->m_IB          = std::move(ibo);
    m->m_IndexCount  = indexCount;
    m->m_IndexFormat = indexFormat;
    return m;
}

void Mesh::UpdateVerticesRaw(const void* data, size_t bytes, size_t byteOffset) {
    if (m_VB) m_VB->Update(data, bytes, byteOffset);
}

namespace {

// Один draw call: предполагает что Material::ApplyPass уже привязал нужный
// pipeline + UBO + текстуры. VBO/IBO связываются здесь, потом draw.
void IssueDraw(const Mesh& m, RHI::IRenderDevice& dev,
               RHI::IBuffer* vb, RHI::IBuffer* ib,
               uint32_t indexCount, uint32_t vertexCount,
               RHI::IndexFormat indexFormat)
{
    dev.BindVertexBuffer(vb);
    if (ib) {
        dev.BindIndexBuffer(ib, indexFormat);
        dev.DrawIndexed(indexCount);
    } else {
        dev.Draw(vertexCount);
    }
    (void)m;
}

void DrawMultiPass(const Mesh& mesh, Material& material,
                   RHI::IBuffer* vb, RHI::IBuffer* ib,
                   uint32_t indexCount, uint32_t vertexCount,
                   RHI::IndexFormat indexFormat)
{
    auto* device = CurrentDevice();
    if (!device || !vb) return;

    const uint32_t passes = material.PassCount();
    if (passes == 0) return;

    // Post-fx occluder: помеченный материал пишет occluder-stencil-бит per-draw
    // (fixed-function, поверх baked pipeline-stencil) - так кастом-меш со своим
    // шейдером/vertex-layout'ом исключается из post-эффекта без правки шейдера.
    // Override ставится ПОСЛЕ ApplyPass (BindPipeline бейкает stencil=off), явно
    // сбрасывается после draw'а (не полагаемся на implicit reset след. BindPipeline).
    const bool occluder = material.IsPostFxOccluder();
    for (uint32_t p = 0; p < passes; ++p) {
        material.ApplyPass(p);
        if (occluder) device->SetStencilState(OccluderStencilWrite());
        IssueDraw(mesh, *device, vb, ib, indexCount, vertexCount, indexFormat);
        if (occluder) device->SetStencilState(StencilDisabled());
    }
}

} // namespace

void Mesh::Draw() const {
    if (!m_Material) return;
    DrawMultiPass(*this, *m_Material, m_VB.get(), m_IB.get(),
                  m_IndexCount, m_VertexCount, m_IndexFormat);
}

void Mesh::Draw(Material& material) const {
    DrawMultiPass(*this, material, m_VB.get(), m_IB.get(),
                  m_IndexCount, m_VertexCount, m_IndexFormat);
}

} // namespace Fire2D::Graphics
