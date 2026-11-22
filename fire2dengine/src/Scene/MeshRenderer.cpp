#include "Fire2D/Scene/MeshRenderer.h"

#include "Fire2D/Graphics/GraphicsContext.h"   // SetModelMatrix
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "BuiltinPassDraw.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/SubMeshOrder.h"

namespace Fire2D {

void MeshRenderer::SetModel(const Graphics::Model& model) {
    mesh      = model.mesh;
    materials = model.materials;
}

Graphics::Material* MeshRenderer::MaterialFor(uint32_t subMeshIndex) const {
    if (subMeshIndex < materials.size() && materials[subMeshIndex])
        return materials[subMeshIndex].get();
    return material.get();
}

int MeshRenderer::RenderQueue() const {
    const uint32_t subMeshes = mesh ? mesh->SubMeshCount() : 1u;
    const int queue = SubMeshMinRenderQueue(subMeshes, [this](uint32_t i) { return MaterialFor(i); });
    return queue >= 0 ? queue : Renderer::RenderQueue();
}

Math::Mat4 MeshRenderer::ModelMatrix(float alpha) const {
    // model = T * R * S (column-major: применяется как T*(R*(S*vert))). T/R/S
    // берутся world-эвалюированными (как в SpriteBatch); для иерархии с parent-
    // rotation + non-uniform child-scale TRS-декомпозиция не воспроизводит точную
    // накопленную матрицу - но это существующая конвенция движка, и для root/
    // props (доминирующий MeshRenderer-кейс) точно.
    return Math::Mat4::Translation(gameObject->RenderPosition(alpha))
         * gameObject->RenderRotation(alpha).ToMat4()
         * Math::Mat4::Scale(gameObject->transform.scale());
}

Math::Mat4 MeshRenderer::LocalToWorldMatrix() const { return ModelMatrix(Graphics::RenderAlpha()); }

Math::Bounds MeshRenderer::Bounds() const {
    if (!gameObject) return {};
    const float alpha = Graphics::RenderAlpha();
    if (!mesh) return Math::Bounds(gameObject->RenderPosition(alpha), { 0.0f, 0.0f, 0.0f });
    return mesh->GetBounds().Transformed(ModelMatrix(alpha));
}

void MeshRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !mesh) return;
    // Дренить накопленные спрайт/линия батчи ПЕРЕД нашим raw draw - сохраняем
    // painter-order внутри прохода (всё что отсортировано до нас уже на экране).
    ctx.FlushBatches();

    // Per-draw MODEL matrix (Unity MeshRenderer): TRS объекта. Шейдер меша
    // (built-in Mesh/SimpleLit / кастомный) умножает позицию на u_Model.
    // Сбрасываем в identity после, чтобы не утекло в последующие батчи/меши.
    const Math::Mat4 model = ModelMatrix(ctx.renderAlpha);
    Graphics::SetModelMatrix(model);
    Graphics::SetReceiveShadows(receiveShadows);

    const uint32_t subMeshes = mesh->SubMeshCount();
    if (subMeshes == 1 && materials.empty() && !material) {
        mesh->Draw();                       // материал, вшитый в сам Mesh
    } else {
        SubMeshDrawOrder(subMeshes, [this](uint32_t i) { return MaterialFor(i); }, m_DrawOrder);
        for (uint32_t i : m_DrawOrder) mesh->DrawSubMesh(i, *MaterialFor(i));
    }
    Graphics::SetModelMatrix(Math::Mat4::Identity());
    Graphics::SetReceiveShadows(true);
}

bool MeshRenderer::CanCastShadows() const {
    return mesh && detail::CanDrawEnginePass(*mesh, Graphics::ShaderLightMode::ShadowCaster,
                                               [this](uint32_t i) { return MaterialFor(i); });
}

void MeshRenderer::RenderShadowCaster(float renderAlpha) {
    if (!IsEnabled() || !mesh) return;
    Graphics::SetModelMatrix(ModelMatrix(renderAlpha));
    detail::DrawShadowCasterSubMeshes(*mesh, shadowCastingMode,
                                      [this](uint32_t i) { return MaterialFor(i); }, m_ShadowCasters);
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

bool MeshRenderer::CanRenderDepthNormals() const {
    return mesh && detail::CanDrawEnginePass(*mesh, Graphics::ShaderLightMode::DepthNormals,
                                               [this](uint32_t i) { return MaterialFor(i); });
}

void MeshRenderer::RenderDepthNormals(float renderAlpha) {
    if (!IsEnabled() || !mesh) return;
    Graphics::SetModelMatrix(ModelMatrix(renderAlpha));
    detail::DrawDepthNormalsSubMeshes(*mesh, [this](uint32_t i) { return MaterialFor(i); }, m_DepthNormals);
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

} // namespace Fire2D
