// Mesh: данные скиннинга и шейпкеев, CPU-копии, замена индексов.

#include "Fire2D/Graphics/Mesh.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/IO/Mesh/MeshData.h"

#include <cstring>

namespace Fire2D::Graphics {

void Mesh::KeepSkinData(const IO::MeshData& data, std::vector<VertexLit> restVertices) {
    // CPU-копии - только мешу со скином, шейпкеями или вторым UV (их читают
    // скиннинг, трассировка и игра); простой меш живёт только на GPU.
    if (data.boneWeights.empty() && data.blendShapes.empty() && data.uv2.empty()) return;
    m_RestVertices     = std::move(restVertices);
    m_Indices          = data.indices;
    m_Bindposes        = data.bindposes;
    m_BoneWeights      = data.boneWeights;
    m_BlendShapes      = data.blendShapes;
    m_BlendShapeDeltas = data.blendShapeDeltas;
    m_UV2              = data.uv2;
}

std::string_view Mesh::GetBlendShapeName(uint32_t index) const {
    return index < m_BlendShapes.size() ? std::string_view(m_BlendShapes[index].name) : std::string_view{};
}

int Mesh::GetBlendShapeIndex(std::string_view name) const {
    for (size_t i = 0; i < m_BlendShapes.size(); ++i)
        if (m_BlendShapes[i].name == name) return int(i);
    return -1;
}

std::span<const BlendShapeDelta> Mesh::GetBlendShapeDeltas(uint32_t index) const {
    if (index >= m_BlendShapes.size()) return {};
    const BlendShape& s = m_BlendShapes[index];
    return std::span<const BlendShapeDelta>(m_BlendShapeDeltas).subspan(s.deltaStart, s.deltaCount);
}

bool Mesh::SetIndices(std::span<const uint32_t> indices, std::vector<SubMesh> subMeshes) {
    auto* device = CurrentDevice();
    if (!device || indices.empty() || m_VertexCount == 0) return false;
    for (uint32_t i : indices)
        if (i >= m_VertexCount) {
            FIRE2D_ERROR("Mesh::SetIndices: index out of range");
            return false;
        }

    const bool u32 = m_VertexCount > 65536u;
    std::vector<uint16_t> i16;
    if (!u32) {
        i16.reserve(indices.size());
        for (uint32_t i : indices) i16.push_back(static_cast<uint16_t>(i));   // < 65536 вершин
    }
    RHI::BufferDesc ib{};
    ib.usage       = RHI::BufferUsage::Index;
    ib.access      = RHI::BufferAccess::Static;
    ib.size        = u32 ? indices.size_bytes() : i16.size() * sizeof(uint16_t);
    ib.initialData = u32 ? static_cast<const void*>(indices.data()) : i16.data();
    auto buffer = device->CreateBuffer(ib);
    if (!buffer) return false;

    m_IB          = std::move(buffer);
    m_IndexCount  = uint32_t(indices.size());
    m_IndexFormat = u32 ? RHI::IndexFormat::UInt32 : RHI::IndexFormat::UInt16;
    if (!m_Indices.empty()) m_Indices.assign(indices.begin(), indices.end());
    SetSubMeshes(std::move(subMeshes));
    return true;
}

std::unique_ptr<Mesh> Mesh::CreateSkinTarget(std::string_view debugName) const {
    if (m_RestVertices.empty() || m_Indices.empty()) return nullptr;
    auto mesh = CreateRaw(m_RestVertices.data(), m_RestVertices.size() * sizeof(VertexLit),
                          uint32_t(m_RestVertices.size()), RHI::BufferAccess::Dynamic, debugName);
    if (!mesh) return nullptr;
    if (!mesh->SetIndices(m_Indices, m_SubMeshes)) return nullptr;
    mesh->m_VertexAttributes = m_VertexAttributes;
    mesh->m_Bounds           = m_Bounds;
    return mesh;
}

} // namespace Fire2D::Graphics
