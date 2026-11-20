#include "Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::Graphics {

namespace {

// Лицевая сторона: обход против часовой в правой системе движка (как GL) - это
// и есть лицевая сторона DXR по умолчанию (её "по часовой" - в левой системе D3D).
// Флаг FrontCounterClockwise перевернул бы HitKind (RenderTests RayTracing/Basic).
constexpr uint8_t kFrontFaceFlags = RHI::RayTracingInstance_None;

RayTracingMaterialData MaterialRecord(const Material* m, std::vector<RHI::ITexture*>& textures,
                                      std::vector<std::shared_ptr<void>>& keepAlive) {
    RayTracingMaterialData d;
    if (!m) return d;
    Math::Vec4 base{ 1, 1, 1, 1 };
    for (const char* name : { "_Tint", "_Color", "_BaseColor" })
        if (m->HasVec4(name)) { base = m->GetVec4(name); break; }
    const Math::Vec4 emission = m->GetVec4("_EmissionColor");
    std::memcpy(d.baseColor, &base, sizeof d.baseColor);
    std::memcpy(d.emission, &emission, sizeof d.emission);
    d.metallic   = m->GetFloat("_Metallic", 0.0f);
    d.smoothness = m->GetFloat("_Smoothness", 0.5f);
    d.specular   = m->GetFloat("_Specular", 0.5f);
    if (m->IsKeywordEnabled("ALPHA_TEST")) d.alphaCutoff = m->GetFloat("_Cutoff", 0.5f);

    std::shared_ptr<Texture> tex = m->GetTexture("_MainTex");
    if (!tex) tex = m->GetTexture("_BaseMap");
    if (tex && tex->Handle()) {
        auto it = std::find(textures.begin(), textures.end(), tex->Handle());
        if (it == textures.end()) {
            textures.push_back(tex->Handle());
            keepAlive.push_back(tex);
            it = textures.end() - 1;
        }
        d.baseMap = int32_t(it - textures.begin());
    }
    return d;
}

uint32_t IndexOf(std::vector<RHI::IBuffer*>& list, RHI::IBuffer* buffer) {
    auto it = std::find(list.begin(), list.end(), buffer);
    if (it != list.end()) return uint32_t(it - list.begin());
    list.push_back(buffer);
    return uint32_t(list.size() - 1);
}

} // namespace

RayTracingAccelerationStructure::RayTracingAccelerationStructure()  = default;
RayTracingAccelerationStructure::~RayTracingAccelerationStructure() = default;

void RayTracingAccelerationStructure::AddInstance(std::shared_ptr<Mesh> mesh,
                                                  std::vector<std::shared_ptr<Material>> materials,
                                                  const Math::Mat4& objectToWorld,
                                                  const RayTracingInstanceSettings& settings) {
    if (!mesh) return;
    m_Instances.push_back({ std::move(mesh), std::move(materials), objectToWorld, settings });
}

void RayTracingAccelerationStructure::ClearInstances() { m_Instances.clear(); }

void RayTracingAccelerationStructure::SetLights(const LightConstantsLayout& lights) {
    auto* device = CurrentDevice();
    if (!device) return;
    if (!m_LightUbo) {
        RHI::BufferDesc d;
        d.usage     = RHI::BufferUsage::Uniform;
        d.access    = RHI::BufferAccess::Dynamic;
        d.size      = sizeof(LightConstantsLayout);
        d.debugName = "RayTracingLights";
        m_LightUbo  = device->CreateBuffer(d);
    }
    if (m_LightUbo) {
        m_LightUbo->Update(&lights, sizeof lights, 0);
        m_HasLights = true;
    }
}

void RayTracingAccelerationStructure::InvalidateMesh(const Mesh* mesh) {
    for (auto it = m_Blas.begin(); it != m_Blas.end();)
        it = it->first.mesh == mesh ? m_Blas.erase(it) : std::next(it);
}

RHI::IAccelerationStructure* RayTracingAccelerationStructure::BottomLevel(const std::shared_ptr<Mesh>& mesh,
                                                                          uint32_t subMesh) {
    const BlasKey key{ mesh.get(), subMesh };
    if (auto it = m_Blas.find(key); it != m_Blas.end()) {
        if (it->second.mesh.lock() == mesh) return it->second.structure.get();
        m_Blas.erase(it);   // по этому адресу уже другой меш
    }
    const VertexAttributes& a = mesh->GetVertexAttributes();
    const uint32_t stride = a.stride ? a.stride
                          : uint32_t(mesh->VertexBuffer()->Size() / std::max(1u, mesh->VertexCount()));
    RHI::RayTracingGeometryDesc g;
    g.vertexBuffer = mesh->VertexBuffer();
    g.vertexOffset = uint64_t(std::max(0, a.position));
    g.vertexStride = stride;
    g.vertexCount  = mesh->VertexCount();
    if (mesh->IsIndexed()) {
        const SubMesh sm = mesh->GetSubMesh(subMesh);
        g.indexBuffer = mesh->IndexBuffer();
        g.indexFormat = mesh->IndexFormat();
        g.firstIndex  = sm.indexStart;
        g.indexCount  = sm.indexCount;
    }
    RHI::BottomLevelASDesc desc;
    desc.geometries = std::span(&g, 1);
    desc.debugName  = "RayTracingMesh";
    auto blas = CurrentDevice()->CreateBottomLevelAS(desc);
    RHI::IAccelerationStructure* out = blas.get();
    if (blas) m_Blas[key] = { mesh, std::move(blas) };
    return out;
}

void RayTracingAccelerationStructure::Upload(std::unique_ptr<RHI::IBuffer>& buffer, const void* data,
                                             std::size_t bytes, uint32_t stride, const char* name) {
    if (bytes == 0) return;
    if (!buffer || buffer->Size() < bytes) {
        RHI::BufferDesc d;
        d.usage     = RHI::BufferUsage::Storage;
        d.access    = RHI::BufferAccess::Dynamic;
        d.size      = std::max<std::size_t>(bytes, buffer ? buffer->Size() * 2 : bytes);
        d.stride    = stride;
        d.debugName = name;
        buffer = CurrentDevice()->CreateBuffer(d);
        if (!buffer) return;
    }
    buffer->Update(data, bytes, 0);
}

void RayTracingAccelerationStructure::Build() {
    auto* device = CurrentDevice();
    if (!device || !device->IsFeatureSupported(RHI::DeviceFeature::RayTracing)) return;

    // Ушедшие меши - их BLAS больше не нужны.
    for (auto it = m_Blas.begin(); it != m_Blas.end();)
        it = it->second.mesh.expired() ? m_Blas.erase(it) : std::next(it);

    std::vector<RHI::RayTracingInstance>  rhi;
    std::vector<RayTracingInstanceData>   instances;
    std::vector<RayTracingGeometryData>   geometries;
    std::vector<RayTracingMaterialData>   materials{ RayTracingMaterialData{} };   // 0 - материала нет
    std::unordered_map<BlasKey, uint32_t, BlasKeyHash>  geometryIndex;
    std::unordered_map<const Material*, uint32_t>       materialIndex;
    m_Buffers.clear();
    m_Textures.clear();
    m_KeepAlive.clear();

    for (const Instance& inst : m_Instances) {
        const Mesh& mesh = *inst.mesh;
        if (!mesh.VertexBuffer() || mesh.VertexCount() < 3) continue;
        m_KeepAlive.push_back(inst.mesh);
        const VertexAttributes& a = mesh.GetVertexAttributes();
        for (uint32_t sub = 0; sub < mesh.SubMeshCount(); ++sub) {
            if (mesh.IsIndexed() && mesh.GetSubMesh(sub).indexCount < 3) continue;
            RHI::IAccelerationStructure* blas = BottomLevel(inst.mesh, sub);
            if (!blas) continue;

            const BlasKey key{ &mesh, sub };
            auto g = geometryIndex.find(key);
            if (g == geometryIndex.end()) {
                RayTracingGeometryData d;
                d.vertexBuffer = IndexOf(m_Buffers, mesh.VertexBuffer());
                d.vertexStride = a.stride ? a.stride : uint32_t(mesh.VertexBuffer()->Size() / mesh.VertexCount());
                d.normalOffset = a.normal;
                d.uvOffset     = a.uv;
                d.colorOffset  = a.color;
                if (mesh.IsIndexed()) {
                    d.indexBuffer = IndexOf(m_Buffers, mesh.IndexBuffer());
                    d.firstIndex  = mesh.GetSubMesh(sub).indexStart;
                    if (mesh.IndexFormat() == RHI::IndexFormat::UInt16) d.flags |= kRayTracingGeometry16BitIndices;
                }
                g = geometryIndex.emplace(key, uint32_t(geometries.size())).first;
                geometries.push_back(d);
            }

            const Material* material = sub < inst.materials.size() ? inst.materials[sub].get() : nullptr;
            auto m = materialIndex.find(material);
            if (m == materialIndex.end()) {
                m = materialIndex.emplace(material, material ? uint32_t(materials.size()) : 0u).first;
                if (material) materials.push_back(MaterialRecord(material, m_Textures, m_KeepAlive));
            }

            RHI::RayTracingInstance ri;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) ri.transform[r][c] = inst.objectToWorld(c, r);
            ri.instanceID    = inst.settings.id;
            ri.mask          = inst.settings.mask;
            ri.hitGroupIndex = inst.settings.hitGroupIndex;
            ri.flags         = kFrontFaceFlags;
            if (inst.settings.doubleSided)                ri.flags |= RHI::RayTracingInstance_TriangleCullDisable;
            if (materials[m->second].alphaCutoff >= 0.0f) ri.flags |= RHI::RayTracingInstance_ForceNonOpaque;
            ri.bottomLevel   = blas;
            rhi.push_back(ri);
            instances.push_back({ g->second, m->second, sub, 0 });
        }
    }

    Upload(m_InstanceData, instances.data(),  instances.size()  * sizeof(RayTracingInstanceData), sizeof(RayTracingInstanceData), "RayTracingInstances");
    Upload(m_GeometryData, geometries.data(), geometries.size() * sizeof(RayTracingGeometryData), sizeof(RayTracingGeometryData), "RayTracingGeometries");
    Upload(m_MaterialData, materials.data(),  materials.size()  * sizeof(RayTracingMaterialData), sizeof(RayTracingMaterialData), "RayTracingMaterials");

    if (!m_TopLevel) {
        RHI::TopLevelASDesc d;
        d.maxInstances = std::max<uint32_t>(64, uint32_t(rhi.size()));
        d.debugName    = "RayTracingScene";
        m_TopLevel     = device->CreateTopLevelAS(d);
        if (!m_TopLevel) return;
    }
    device->BuildTopLevelAS(m_TopLevel.get(), rhi);
    m_BuiltCount = uint32_t(rhi.size());
    m_Built      = true;
}

RHI::RayTracingGlobalBindings RayTracingAccelerationStructure::Globals() const {
    RHI::RayTracingGlobalBindings g;
    g.scene      = m_TopLevel.get();
    g.instances  = m_InstanceData.get();
    g.geometries = m_GeometryData.get();
    g.materials  = m_MaterialData.get();
    g.buffers    = m_Buffers;
    g.textures   = m_Textures;
    return g;
}

} // namespace Fire2D::Graphics
