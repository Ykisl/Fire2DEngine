#include "Fire2D/Scene/SkinnedMeshRenderer.h"

#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/GraphicsContext.h"   // SetModelMatrix
#include "BuiltinPassDraw.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Skeleton.h"
#include "Fire2D/Graphics/Skinning.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/SubMeshOrder.h"

namespace Fire2D {

namespace {

Math::Mat4 WorldMatrix(const GameObject& go) {
    return Math::Mat4::Translation(go.transform.position())
         * go.transform.rotation().ToMat4()
         * Math::Mat4::Scale(go.transform.scale());
}

} // namespace

GameObject* SkinnedMeshRenderer::SetModel(const Graphics::Model& model) {
    sharedMesh = model.mesh;
    materials  = model.materials;
    m_BlendShapeWeights.assign(sharedMesh ? sharedMesh->BlendShapeCount() : 0, 0.0f);

    for (const WeakRef<GameObject>& b : m_CreatedBones)
        if (GameObject* bone = b.Get()) bone->Destroy();
    m_CreatedBones.clear();
    bones.clear();
    rootBone = nullptr;
    if (!model.skeleton || !gameObject || !gameObject->GetScene()) return nullptr;

    Scene& scene = *gameObject->GetScene();
    const auto& src = model.skeleton->bones;
    bones.resize(src.size(), nullptr);
    for (size_t i = 0; i < src.size(); ++i) {
        const Graphics::SkeletonBone& b = src[i];
        auto* go = scene.Instantiate<GameObject>();
        go->name = b.name;
        go->SetParent(b.parent >= 0 ? bones[size_t(b.parent)].Get() : gameObject);
        go->transform.localPosition = b.localPosition;
        go->transform.localRotation = b.localRotation;
        go->transform.localScale    = b.localScale;
        bones[i] = go;
        if (!rootBone && b.parent < 0) rootBone = go;
    }
    m_CreatedBones = bones;
    m_SkinnedFrame = ~0ull;
    return rootBone.Get();
}

GameObject* SkinnedMeshRenderer::FindBone(std::string_view name) const {
    for (const WeakRef<GameObject>& b : bones)
        if (GameObject* bone = b.Get(); bone && bone->name == name) return bone;
    return nullptr;
}

float SkinnedMeshRenderer::GetBlendShapeWeight(int index) const {
    return index >= 0 && size_t(index) < m_BlendShapeWeights.size() ? m_BlendShapeWeights[size_t(index)] : 0.0f;
}

void SkinnedMeshRenderer::SetBlendShapeWeight(int index, float weight) {
    if (!sharedMesh || index < 0 || uint32_t(index) >= sharedMesh->BlendShapeCount()) return;
    if (m_BlendShapeWeights.size() < sharedMesh->BlendShapeCount())
        m_BlendShapeWeights.resize(sharedMesh->BlendShapeCount(), 0.0f);
    if (m_BlendShapeWeights[size_t(index)] == weight) return;
    m_BlendShapeWeights[size_t(index)] = weight;
    m_SkinnedFrame = ~0ull;
}

bool SkinnedMeshRenderer::SetBlendShapeWeight(std::string_view name, float weight) {
    const int index = sharedMesh ? sharedMesh->GetBlendShapeIndex(name) : -1;
    if (index < 0) return false;
    SetBlendShapeWeight(index, weight);
    return true;
}

Graphics::Material* SkinnedMeshRenderer::MaterialFor(uint32_t subMeshIndex) const {
    if (subMeshIndex < materials.size() && materials[subMeshIndex])
        return materials[subMeshIndex].get();
    return material.get();
}

int SkinnedMeshRenderer::RenderQueue() const {
    const uint32_t subMeshes = sharedMesh ? sharedMesh->SubMeshCount() : 1u;
    const int queue = SubMeshMinRenderQueue(subMeshes, [this](uint32_t i) { return MaterialFor(i); });
    return queue >= 0 ? queue : Renderer::RenderQueue();
}

Math::Mat4 SkinnedMeshRenderer::LocalToWorldMatrix() const {
    return gameObject ? WorldMatrix(*gameObject) : Math::Mat4::Identity();
}

bool SkinnedMeshRenderer::NeedsSkinning() const {
    return sharedMesh && !sharedMesh->GetRestVertices().empty() &&
           (sharedMesh->HasBoneWeights() || sharedMesh->BlendShapeCount() > 0);
}

std::shared_ptr<Graphics::Mesh> SkinnedMeshRenderer::SkinnedMesh() const {
    if (!NeedsSkinning()) return sharedMesh;
    if (m_SkinnedFrame != Time::FrameCount() || m_SkinnedFrom != sharedMesh.get()) UpdateSkinnedMesh();
    return m_Skinned ? m_Skinned : sharedMesh;
}

void SkinnedMeshRenderer::UpdateSkinnedMesh() const {
    if (!NeedsSkinning()) return;
    const Graphics::Mesh& mesh = *sharedMesh;
    // Новый меш или сменились индексы (SetIndices) - новый буфер результата.
    if (!m_Skinned || m_SkinnedFrom != &mesh || m_SkinnedIndices != mesh.IndexBuffer()) {
        m_Skinned        = mesh.CreateSkinTarget("SkinnedMeshRenderer");
        m_SkinnedFrom    = &mesh;
        m_SkinnedIndices = mesh.IndexBuffer();
        if (!m_Skinned) return;
    }
    m_SkinnedFrame = Time::FrameCount();

    const auto rest = mesh.GetRestVertices();
    m_Morphed.assign(rest.begin(), rest.end());
    for (uint32_t i = 0; i < mesh.BlendShapeCount() && i < m_BlendShapeWeights.size(); ++i)
        if (m_BlendShapeWeights[i] != 0.0f)
            Graphics::ApplyBlendShape(m_Morphed, mesh.GetBlendShapeDeltas(i), m_BlendShapeWeights[i] * 0.01f);

    Math::Bounds bounds;
    m_Output.resize(m_Morphed.size());
    if (mesh.HasBoneWeights()) {
        // skin = inv(мир рендерера) * мир кости * bindpose: результат - в
        // пространстве объекта рендерера.
        const auto bindposes = mesh.GetBindposes();
        const Math::Mat4 toLocal = Math::Mat4::Inverse(LocalToWorldMatrix());
        m_SkinMatrices.resize(bindposes.size());
        for (size_t b = 0; b < bindposes.size(); ++b) {
            const GameObject* bone = b < bones.size() ? bones[b].Get() : nullptr;
            m_SkinMatrices[b] = bone ? toLocal * WorldMatrix(*bone) * bindposes[b] : Math::Mat4::Identity();
        }
        Graphics::SkinVertices(m_Morphed, mesh.GetBoneWeights(), m_SkinMatrices, m_Output, &bounds);
    } else {
        m_Output = m_Morphed;
        bounds   = Math::Bounds(m_Output.front().position, { 0.0f, 0.0f, 0.0f });
        for (const auto& v : m_Output) bounds.Encapsulate(v.position);
    }
    m_Skinned->UpdateVertices(std::span<const Graphics::VertexLit>(m_Output));
    m_Skinned->SetBounds(bounds);
}

Math::Bounds SkinnedMeshRenderer::Bounds() const {
    if (!gameObject) return {};
    const auto mesh = SkinnedMesh();
    if (!mesh) return Math::Bounds(gameObject->transform.position(), { 0.0f, 0.0f, 0.0f });
    return mesh->GetBounds().Transformed(LocalToWorldMatrix());
}

void SkinnedMeshRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled()) return;
    const auto mesh = SkinnedMesh();
    if (!mesh) return;
    ctx.FlushBatches();

    Graphics::SetModelMatrix(LocalToWorldMatrix());
    Graphics::SetReceiveShadows(receiveShadows);
    SubMeshDrawOrder(mesh->SubMeshCount(), [this](uint32_t i) { return MaterialFor(i); }, m_DrawOrder);
    for (uint32_t i : m_DrawOrder) mesh->DrawSubMesh(i, *MaterialFor(i));
    Graphics::SetModelMatrix(Math::Mat4::Identity());
    Graphics::SetReceiveShadows(true);
}

bool SkinnedMeshRenderer::CanCastShadows() const {
    return sharedMesh && detail::CanDrawEnginePass(*sharedMesh, Graphics::ShaderLightMode::ShadowCaster,
                                               [this](uint32_t i) { return MaterialFor(i); });
}

void SkinnedMeshRenderer::RenderShadowCaster(float renderAlpha) {
    (void)renderAlpha;   // поза кадра - SkinnedMesh() (скиннинг раз за кадр)
    if (!IsEnabled()) return;
    const auto mesh = SkinnedMesh();
    if (!mesh) return;
    Graphics::SetModelMatrix(LocalToWorldMatrix());
    detail::DrawShadowCasterSubMeshes(*mesh, shadowCastingMode,
                                      [this](uint32_t i) { return MaterialFor(i); }, m_ShadowCasters);
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

bool SkinnedMeshRenderer::CanRenderDepthNormals() const {
    return sharedMesh && detail::CanDrawEnginePass(*sharedMesh, Graphics::ShaderLightMode::DepthNormals,
                                               [this](uint32_t i) { return MaterialFor(i); });
}

void SkinnedMeshRenderer::RenderDepthNormals(float renderAlpha) {
    (void)renderAlpha;   // поза кадра - SkinnedMesh() (скиннинг раз за кадр)
    if (!IsEnabled()) return;
    const auto mesh = SkinnedMesh();
    if (!mesh) return;
    Graphics::SetModelMatrix(LocalToWorldMatrix());
    detail::DrawDepthNormalsSubMeshes(*mesh, [this](uint32_t i) { return MaterialFor(i); }, m_DepthNormals);
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

} // namespace Fire2D
