#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/IO/Mesh/MeshData.h"
#include "Fire2D/Core/Log.h"

#include <cstddef>
#include <cstring>
#include <string>

namespace Fire2D::Graphics {

Mesh& Mesh::operator=(Mesh&&) noexcept = default;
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
    vb.stride      = uint32_t(vertexBytes / vertexCount);   // шаг вершины - отрисовка берёт его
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
// first/count - индексы у индексного меша, вершины у не-индексного.
void IssueDraw(RHI::IRenderDevice& dev,
               RHI::IBuffer* vb, RHI::IBuffer* ib,
               uint32_t first, uint32_t count,
               RHI::IndexFormat indexFormat)
{
    dev.BindVertexBuffer(vb);
    if (ib) {
        dev.BindIndexBuffer(ib, indexFormat);
        dev.DrawIndexed(count, first);
    } else {
        dev.Draw(count, first);
    }
}

void DrawMultiPass(Material& material,
                   RHI::IBuffer* vb, RHI::IBuffer* ib,
                   uint32_t first, uint32_t count,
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
        if (!material.IsForwardPass(p)) continue;   // ShadowCaster / DepthNormals - проходы движка
        material.ApplyPass(p);
        if (occluder) device->SetStencilState(OccluderStencilWrite());
        IssueDraw(*device, vb, ib, first, count, indexFormat);
        if (occluder) device->SetStencilState(StencilDisabled());
    }
}

} // namespace

void Mesh::Draw() const {
    if (!m_Material) return;
    Draw(*m_Material);
}

void Mesh::Draw(Material& material) const {
    DrawMultiPass(material, m_VB.get(), m_IB.get(),
                  0, m_IB ? m_IndexCount : m_VertexCount, m_IndexFormat);
}

void Mesh::DrawSubMesh(uint32_t index, Material& material) const {
    const SubMesh sm = GetSubMesh(index);
    if (sm.indexCount == 0) return;
    DrawMultiPass(material, m_VB.get(), m_IB.get(), sm.indexStart, sm.indexCount, m_IndexFormat);
}

void Mesh::DrawSubMeshPass(uint32_t index, Material& material, uint32_t passIdx) const {
    auto* device = CurrentDevice();
    const SubMesh sm = GetSubMesh(index);
    if (!device || !m_VB || sm.indexCount == 0 || passIdx >= material.PassCount()) return;
    material.ApplyPass(passIdx);
    IssueDraw(*device, m_VB.get(), m_IB.get(), sm.indexStart, sm.indexCount, m_IndexFormat);
}

SubMesh Mesh::GetSubMesh(uint32_t index) const {
    if (m_SubMeshes.empty()) {
        if (index != 0) return {};
        return { 0, m_IB ? m_IndexCount : m_VertexCount };
    }
    return index < m_SubMeshes.size() ? m_SubMeshes[index] : SubMesh{};
}

void Mesh::SetSubMeshes(std::vector<SubMesh> subMeshes) {
    const uint32_t total = m_IB ? m_IndexCount : m_VertexCount;
    for (auto& sm : subMeshes) {
        if (sm.indexStart > total) sm.indexStart = total;
        if (sm.indexCount > total - sm.indexStart) sm.indexCount = total - sm.indexStart;
    }
    m_SubMeshes = std::move(subMeshes);
}

// --- Из MeshData --------------------------------------------------------------

std::unique_ptr<Mesh> Mesh::Create(const IO::MeshData& data, std::string_view debugName) {
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Mesh::Create: no active render device");
        return nullptr;
    }
    std::string error;
    if (!data.IsValid(&error)) {
        FIRE2D_ERROR("Mesh::Create: " + error + (debugName.empty() ? "" : " (" + std::string(debugName) + ")"));
        return nullptr;
    }

    // UV данных сверху вниз (конвенция движка) - на GL-бэкенде (flip-on-upload)
    // переворачиваем, ровно как SpriteBatch для спрайтов. Цвет вершин -
    // author-значения: в render-space на границе записи в GPU.
    std::vector<VertexLit> vertices = data.vertices;
    const bool flipV  = device->IsYFlipped();
    const bool linear = ColorPipeline::LinearEnabled();
    if (flipV || linear) {
        for (auto& v : vertices) {
            if (flipV)  v.uv.y  = 1.0f - v.uv.y;
            if (linear) v.color = ColorPipeline::ToRender(v.color);
        }
    }

    const uint32_t vertexCount = uint32_t(vertices.size());
    const uint32_t indexCount  = uint32_t(data.indices.size());
    std::unique_ptr<Mesh> mesh;
    if (vertexCount > 65536u) {
        mesh = CreateIndexedRaw(vertices.data(), vertices.size() * sizeof(VertexLit), vertexCount,
                                data.indices.data(), data.indices.size() * sizeof(uint32_t), indexCount,
                                RHI::IndexFormat::UInt32, RHI::BufferAccess::Static, debugName);
    } else {
        std::vector<uint16_t> i16;   // вершин <= 65536 - индексы влезают
        i16.reserve(data.indices.size());
        for (uint32_t i : data.indices) i16.push_back(static_cast<uint16_t>(i));
        mesh = CreateIndexedRaw(vertices.data(), vertices.size() * sizeof(VertexLit), vertexCount,
                                i16.data(), i16.size() * sizeof(uint16_t), indexCount,
                                RHI::IndexFormat::UInt16, RHI::BufferAccess::Static, debugName);
    }
    if (!mesh) return nullptr;
    mesh->m_VertexAttributes = VertexAttributesOf<VertexLit>::Get();
    mesh->SetSubMeshes(data.subMeshes);
    mesh->SetBounds(data.bounds);
    mesh->KeepSkinData(data, std::move(vertices));
    return mesh;
}

} // namespace Fire2D::Graphics
