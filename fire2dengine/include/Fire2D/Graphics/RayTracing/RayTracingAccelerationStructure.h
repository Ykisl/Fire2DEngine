#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/RayTracing/RayTracingInstanceSettings.h"
#include "Fire2D/Graphics/RayTracing/RayTracingSceneLayout.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/RHI/IAccelerationStructure.h"
#include "Fire2D/RHI/IBuffer.h"
#include "Fire2D/RHI/RayTracingDispatchDesc.h"

#include <memory>
#include <unordered_map>
#include <vector>

namespace Fire2D::Graphics {

class Material;
class Mesh;

// Сцена для трассировки лучей (Unity RayTracingAccelerationStructure): экземпляры
// мешей с материалами и мировыми матрицами -> BLAS (по одному на сабмеш меша,
// кэшируются между кадрами) + TLAS + данные для хит-шейдеров (GetHitSurface:
// вершины, индексы, материалы, базовые текстуры).
//
//   RayTracingAccelerationStructure scene;
//   // каждый кадр (после движения объектов):
//   scene.ClearInstances();
//   AddRayTracingInstances(scene, *GetScene());   // Scene/RayTracingInstances.h - все MeshRenderer'ы
//   scene.Build();
//   shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
//
// Экземпляр - снимок (меш, материалы, матрица) до ClearInstances. Меш держится
// shared_ptr'ом; изменил вершины меша - InvalidateMesh (BLAS пересоберётся).
// Без поддержки трассировки (GL, видеокарта без DXR) Build - no-op.
class FIRE2D_EXPORT RayTracingAccelerationStructure {
public:
    RayTracingAccelerationStructure();
    ~RayTracingAccelerationStructure();
    RayTracingAccelerationStructure(const RayTracingAccelerationStructure&)            = delete;
    RayTracingAccelerationStructure& operator=(const RayTracingAccelerationStructure&) = delete;

    // materials[i] - материал сабмеша i (нет / null - белый матовый). Материал даёт
    // _Tint|_Color|_BaseColor, _EmissionColor, _Metallic, _Smoothness, _Specular,
    // _MainTex|_BaseMap, _Cutoff (при ALPHA_TEST).
    void AddInstance(std::shared_ptr<Mesh> mesh, std::vector<std::shared_ptr<Material>> materials,
                     const Math::Mat4& objectToWorld, const RayTracingInstanceSettings& settings = {});
    void     ClearInstances();
    uint32_t InstanceCount() const { return uint32_t(m_Instances.size()); }

    // Свет для GetLight / SampleAmbient шейдеров (AddRayTracingInstances ставит
    // свет сцены). Не задан - LightConstants последнего рендера сцены.
    void SetLights(const LightConstantsLayout& lights);

    // BLAS для новых сабмешей, буферы данных, TLAS. Звать после AddInstance и
    // до Dispatch (команды идут в кадр по порядку).
    void Build();
    // Пересобрать BLAS меша при следующем Build (вершины изменились).
    void InvalidateMesh(const Mesh* mesh);

    // Экземпляров TLAS (сабмешей) в последней сборке.
    uint32_t BuiltInstanceCount() const { return m_BuiltCount; }
    bool     IsBuilt() const { return m_TopLevel != nullptr && m_Built; }

    // Для RayTracingShader: TLAS + данные сцены (space1..3) и свет.
    RHI::IAccelerationStructure*  TopLevel() const { return m_TopLevel.get(); }
    RHI::RayTracingGlobalBindings Globals() const;
    RHI::IBuffer*                 Lights() const { return m_HasLights ? m_LightUbo.get() : nullptr; }

private:
    struct Instance {
        std::shared_ptr<Mesh>                  mesh;
        std::vector<std::shared_ptr<Material>> materials;
        Math::Mat4                             objectToWorld;
        RayTracingInstanceSettings             settings;
    };
    struct BlasKey {
        const Mesh* mesh;
        uint32_t    subMesh;
        bool operator==(const BlasKey& o) const { return mesh == o.mesh && subMesh == o.subMesh; }
    };
    struct BlasKeyHash {
        std::size_t operator()(const BlasKey& k) const {
            return std::hash<const void*>()(k.mesh) ^ (std::size_t(k.subMesh) * 0x9E3779B97F4A7C15ull);
        }
    };
    struct Blas {
        std::weak_ptr<Mesh>                          mesh;   // адрес мог достаться новому мешу
        std::unique_ptr<RHI::IAccelerationStructure> structure;
    };

    RHI::IAccelerationStructure* BottomLevel(const std::shared_ptr<Mesh>& mesh, uint32_t subMesh);
    // Данные в storage-буфер (растёт по надобности).
    static void Upload(std::unique_ptr<RHI::IBuffer>& buffer, const void* data, std::size_t bytes,
                       uint32_t stride, const char* name);

    std::vector<Instance>                                m_Instances;
    std::unordered_map<BlasKey, Blas, BlasKeyHash>       m_Blas;
    std::unique_ptr<RHI::IAccelerationStructure>         m_TopLevel;
    std::unique_ptr<RHI::IBuffer>                        m_InstanceData, m_GeometryData, m_MaterialData;
    std::vector<RHI::IBuffer*>                           m_Buffers;    // space2
    std::vector<RHI::ITexture*>                          m_Textures;   // space3
    std::vector<std::shared_ptr<void>>                   m_KeepAlive;  // меши и текстуры последней сборки (их буферы - в Globals)
    std::unique_ptr<RHI::IBuffer>                        m_LightUbo;
    bool                                                 m_HasLights  = false;
    bool                                                 m_Built      = false;
    uint32_t                                             m_BuiltCount = 0;
};

} // namespace Fire2D::Graphics
