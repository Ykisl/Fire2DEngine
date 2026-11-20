// Mesh: данные скиннинга и шейпкеев (.fmesh v2), CPU-копии, замена индексов.

#include "Fire2D/Graphics/Mesh.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/IO/Mesh/Fmesh.h"

#include <cstring>

namespace Fire2D::Graphics {

void Mesh::LoadSkinData(const IO::FmeshView& view, std::span<const VertexLit> restVertices) {
    const IO::FmeshHeader& h = view.header;
    if (h.boneCount == 0 && h.blendShapeCount == 0 && !view.HasUv1()) return;

    m_RestVertices.assign(restVertices.begin(), restVertices.end());
    m_Indices.resize(h.indexCount);
    for (uint32_t i = 0; i < h.indexCount; ++i) m_Indices[i] = view.Index(i);

    m_Bindposes.resize(h.boneCount);
    for (uint32_t b = 0; b < h.boneCount; ++b)
        std::memcpy(m_Bindposes[b].m, view.Bone(b).inverseBind, sizeof m_Bindposes[b].m);
    if (h.boneCount > 0) {
        m_BoneWeights.resize(h.vertexCount);
        for (uint32_t v = 0; v < h.vertexCount; ++v) {
            const IO::FmeshSkin s = view.Skin(v);
            std::memcpy(m_BoneWeights[v].boneIndex, s.bones,   sizeof s.bones);
            std::memcpy(m_BoneWeights[v].weight,    s.weights, sizeof s.weights);
        }
    }

    m_BlendShapes.resize(h.blendShapeCount);
    for (uint32_t i = 0; i < h.blendShapeCount; ++i) {
        const IO::FmeshBlendShape s = view.BlendShape(i);
        m_BlendShapes[i] = { std::string(view.String(s.nameOffset, s.nameLength)), s.deltaStart, s.deltaCount };
    }
    m_BlendShapeDeltas.resize(h.blendShapeDeltaCount);
    for (uint32_t i = 0; i < h.blendShapeDeltaCount; ++i) {
        const IO::FmeshBlendShapeDelta d = view.BlendShapeDelta(i);
        m_BlendShapeDeltas[i] = { d.vertex, { d.position[0], d.position[1], d.position[2] },
                                            { d.normal[0],   d.normal[1],   d.normal[2] } };
    }

    if (view.HasUv1()) {
        m_UV2.resize(h.vertexCount);
        for (uint32_t v = 0; v < h.vertexCount; ++v) {
            float uv[2];
            view.Uv1(v, uv);
            m_UV2[v] = { uv[0], uv[1] };
        }
    }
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
