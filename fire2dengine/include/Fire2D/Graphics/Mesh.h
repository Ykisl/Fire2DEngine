#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/BlendShape.h"
#include "Fire2D/Graphics/BlendShapeDelta.h"
#include "Fire2D/Graphics/BoneWeight.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/VertexAttributes.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Fire2D::IO { struct FmeshView; }

namespace Fire2D::Graphics {

// Диапазон индексов, рисуемый своим материалом (Unity SubMeshDescriptor).
// MeshRenderer рисует сабмеш i материалом materials[i].
struct SubMesh {
    uint32_t indexStart = 0;
    uint32_t indexCount = 0;
};

// std::dynamic_extent = SIZE_MAX по стандарту; используем свою константу,
// чтобы старые IntelliSense не ругались.
inline constexpr std::size_t kDynamicExtent = static_cast<std::size_t>(-1);

// Геометрия как единый объект: vertex-буфер + (опционально) index-буфер.
// Все фабрики и методы используют активное устройство из GraphicsContext -
// пользователь не передаёт device.
//
//   struct Vertex { Vec2 pos; Vec4 color; };
//   std::array verts = { Vertex{...}, ... };
//   auto mesh = Graphics::Mesh::Create(std::span{verts});
//   shader->Bind();
//   mesh->Draw();
class FIRE2D_EXPORT Mesh {
public:
    Mesh(const Mesh&)            = delete;
    Mesh& operator=(const Mesh&) = delete;
    ~Mesh();

    // --- Без индексов -----------------------------------------------------
    template<typename Vertex, std::size_t Extent = kDynamicExtent>
    static std::unique_ptr<Mesh> Create(
        std::span<Vertex, Extent> vertices,
        RHI::BufferAccess access = RHI::BufferAccess::Static,
        std::string_view debugName = {})
    {
        auto mesh = CreateRaw(
            vertices.data(), vertices.size_bytes(),
            (uint32_t)vertices.size(), access, debugName);
        if (mesh) mesh->m_VertexAttributes = VertexAttributesOf<std::remove_const_t<Vertex>>::Get();
        return mesh;
    }

    // --- С индексами ------------------------------------------------------
    template<typename Vertex, typename Index,
             std::size_t VE = kDynamicExtent,
             std::size_t IE = kDynamicExtent>
    static std::unique_ptr<Mesh> CreateIndexed(
        std::span<Vertex, VE> vertices,
        std::span<Index,  IE> indices,
        RHI::BufferAccess access = RHI::BufferAccess::Static,
        std::string_view debugName = {})
    {
        using IndexRaw = std::remove_const_t<Index>;
        static_assert(sizeof(IndexRaw) == 2 || sizeof(IndexRaw) == 4,
                      "Index type must be 16-bit or 32-bit unsigned integer");
        static_assert(std::is_integral_v<IndexRaw> && std::is_unsigned_v<IndexRaw>,
                      "Index type must be unsigned integral");
        const RHI::IndexFormat fmt = (sizeof(IndexRaw) == 2)
            ? RHI::IndexFormat::UInt16 : RHI::IndexFormat::UInt32;

        auto mesh = CreateIndexedRaw(
            vertices.data(), vertices.size_bytes(), (uint32_t)vertices.size(),
            indices.data(),  indices.size_bytes(),  (uint32_t)indices.size(),
            fmt, access, debugName);
        if (mesh) mesh->m_VertexAttributes = VertexAttributesOf<std::remove_const_t<Vertex>>::Get();
        return mesh;
    }

    // --- Из запечённой модели (.fmesh, Fire2DMeshc) -----------------------
    // Вершины - VertexLit; сабмеши и bounds - из файла. UV файла top-down -
    // на бэкендах с IsYFlipped() v переворачивается при загрузке; цвета
    // вершин переводятся в render-space (ColorPipeline::ToRender).
    // nullptr - не .fmesh / битый blob / нет устройства (причина в логе).
    static std::unique_ptr<Mesh> FromMemory(const void* data, size_t size,
                                            std::string_view debugName = {});
    static std::unique_ptr<Mesh> FromFmesh(const IO::FmeshView& view,
                                           std::string_view debugName = {});

    // --- Обновление (для Dynamic/Stream буферов) -------------------------
    template<typename Vertex, std::size_t Extent = kDynamicExtent>
    void UpdateVertices(std::span<Vertex, Extent> data, size_t elementOffset = 0) {
        UpdateVerticesRaw(data.data(), data.size_bytes(),
                          elementOffset * sizeof(Vertex));
    }

    // --- Материал ---------------------------------------------------------
    // Материал = шейдер + uniform'ы. Несколько мешей могут шарить один.
    void                      SetMaterial(std::shared_ptr<Material> m) { m_Material = std::move(m); }
    std::shared_ptr<Material> GetMaterial() const                      { return m_Material; }

    // Shortcut: оборачивает шейдер в Material без своих uniform'ов.
    // Удобно, когда нужно просто привязать шейдер и не возиться с материалом.
    void SetShader(std::shared_ptr<Shader> shader) {
        m_Material = std::make_shared<Material>(std::move(shader));
    }

    // --- Рисование --------------------------------------------------------
    // Если у меша есть материал - применяет его (биндит шейдер + uniform'ы)
    // и рисует. Иначе предполагается, что шейдер уже привязан заранее.
    void Draw() const;
    // Явно указать материал для этого вызова (переопределяет m_Material).
    void Draw(Material& material) const;
    // Один сабмеш (индекс-диапазон) материалом material.
    void DrawSubMesh(uint32_t index, Material& material) const;

    // --- Сабмеши (Unity Mesh.subMeshCount / GetSubMesh) -------------------
    // Пустой список = один неявный сабмеш на весь меш: SubMeshCount() == 1,
    // GetSubMesh(0) - все индексы (или все вершины у не-индексного меша).
    uint32_t SubMeshCount() const { return m_SubMeshes.empty() ? 1u : uint32_t(m_SubMeshes.size()); }
    SubMesh  GetSubMesh(uint32_t index) const;
    // Диапазоны обрезаются по IndexCount(); у не-индексного меша игнорируются.
    void     SetSubMeshes(std::vector<SubMesh> subMeshes);

    // --- Границы (Unity Mesh.bounds) - AABB в пространстве меша ----------
    // .fmesh/примитивы ставят сами; для Create() - SetBounds/RecalculateBounds-
    // аналог на стороне вызывающего (у Mesh нет CPU-копии вершин).
    const Math::Bounds& GetBounds() const          { return m_Bounds; }
    void                SetBounds(const Math::Bounds& b) { m_Bounds = b; }

    // --- Скиннинг и шейпкеи (Unity Mesh.bindposes / boneWeights / blend shapes)
    // Есть у скинированного .fmesh; рисует их SkinnedMeshRenderer. Индекс
    // кости - индекс bindpose (= SkinnedMeshRenderer::bones, Model::skeleton).
    // bindpose переводит вершину из пространства меша в пространство кости в
    // позе привязки: skin = (мир кости) * bindpose.
    bool HasBoneWeights() const { return !m_BoneWeights.empty(); }
    std::span<const Math::Mat4> GetBindposes()   const { return m_Bindposes; }
    std::span<const BoneWeight> GetBoneWeights() const { return m_BoneWeights; }

    uint32_t         BlendShapeCount() const { return uint32_t(m_BlendShapes.size()); }
    std::string_view GetBlendShapeName(uint32_t index) const;
    int              GetBlendShapeIndex(std::string_view name) const;   // -1 - нет
    std::span<const BlendShapeDelta> GetBlendShapeDeltas(uint32_t index) const;

    // CPU-копии (Unity Read/Write) - есть у меша со скином или шейпкеями:
    // вершины покоя ровно как в GPU-буфере (render-space: UV под бэкенд, цвет
    // в рабочем пространстве), индексы, второй UV-канал (Unity uv2,
    // TEXCOORD1; top-down, как в файле). Пусто - копий нет.
    std::span<const VertexLit>  GetRestVertices() const { return m_RestVertices; }
    std::span<const uint32_t>   GetIndices()      const { return m_Indices; }
    std::span<const Math::Vec2> GetUV2()          const { return m_UV2; }

    // Заменить индексы и сабмеши (Unity SetTriangles/SetSubMeshes): например
    // убрать треугольники, которые скрывает одежда. Индексы < VertexCount();
    // CPU-копия индексов (если была) обновляется. false - пусто/нет устройства.
    bool SetIndices(std::span<const uint32_t> indices, std::vector<SubMesh> subMeshes);

    // Меш для результата скиннинга: вершины покоя в Dynamic-буфере (их
    // перезаписывает UpdateVertices), те же индексы, сабмеши, раскладка и
    // границы. nullptr - нет CPU-копий вершин.
    std::unique_ptr<Mesh> CreateSkinTarget(std::string_view debugName = {}) const;

    // --- Раскладка вершины (для чтения вершин шейдерами трассировки) -------
    const VertexAttributes& GetVertexAttributes() const { return m_VertexAttributes; }
    void SetVertexAttributes(const VertexAttributes& a) { m_VertexAttributes = a; }

    // --- Информация -------------------------------------------------------
    uint32_t VertexCount() const { return m_VertexCount; }
    uint32_t IndexCount()  const { return m_IndexCount;  }
    bool     IsIndexed()   const { return m_IB != nullptr; }

    RHI::IBuffer*    VertexBuffer() const { return m_VB.get(); }
    RHI::IBuffer*    IndexBuffer()  const { return m_IB.get(); }
    RHI::IndexFormat IndexFormat()  const { return m_IndexFormat; }

private:
    Mesh() = default;

    static std::unique_ptr<Mesh> CreateRaw(
        const void* vertexData, size_t vertexBytes, uint32_t vertexCount,
        RHI::BufferAccess access, std::string_view debugName);

    static std::unique_ptr<Mesh> CreateIndexedRaw(
        const void* vertexData, size_t vertexBytes, uint32_t vertexCount,
        const void* indexData,  size_t indexBytes,  uint32_t indexCount,
        RHI::IndexFormat indexFormat,
        RHI::BufferAccess access, std::string_view debugName);

    void UpdateVerticesRaw(const void* data, size_t bytes, size_t byteOffset);
    // Скелет-независимые данные скиннинга из .fmesh (MeshSkin.cpp).
    void LoadSkinData(const IO::FmeshView& view, std::span<const VertexLit> restVertices);

    std::unique_ptr<RHI::IBuffer> m_VB;
    std::unique_ptr<RHI::IBuffer> m_IB;
    std::shared_ptr<Material>     m_Material;
    std::vector<SubMesh>          m_SubMeshes;
    Math::Bounds                  m_Bounds;
    VertexAttributes              m_VertexAttributes;
    std::vector<Math::Mat4>       m_Bindposes;
    std::vector<BoneWeight>       m_BoneWeights;
    std::vector<BlendShape>       m_BlendShapes;
    std::vector<BlendShapeDelta>  m_BlendShapeDeltas;
    std::vector<VertexLit>        m_RestVertices;
    std::vector<uint32_t>         m_Indices;
    std::vector<Math::Vec2>       m_UV2;
    uint32_t         m_VertexCount = 0;
    uint32_t         m_IndexCount  = 0;
    RHI::IndexFormat m_IndexFormat = RHI::IndexFormat::UInt16;
};

} // namespace Fire2D::Graphics
