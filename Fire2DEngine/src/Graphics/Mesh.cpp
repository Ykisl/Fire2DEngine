#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/GraphicsContext.h"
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

void Mesh::Draw() const {
    if (m_Material) m_Material->Apply();
    auto* device = CurrentDevice();
    if (!device || !m_VB) return;
    device->BindVertexBuffer(m_VB.get());
    if (m_IB) {
        device->BindIndexBuffer(m_IB.get(), m_IndexFormat);
        device->DrawIndexed(m_IndexCount);
    } else {
        device->Draw(m_VertexCount);
    }
}

void Mesh::Draw(Material& material) const {
    material.Apply();
    auto* device = CurrentDevice();
    if (!device || !m_VB) return;
    device->BindVertexBuffer(m_VB.get());
    if (m_IB) {
        device->BindIndexBuffer(m_IB.get(), m_IndexFormat);
        device->DrawIndexed(m_IndexCount);
    } else {
        device->Draw(m_VertexCount);
    }
}

} // namespace Fire2D::Graphics
