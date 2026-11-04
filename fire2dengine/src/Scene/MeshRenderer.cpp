#include "Fire2D/Scene/MeshRenderer.h"

#include "Fire2D/Graphics/GraphicsContext.h"   // SetModelMatrix
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"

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
    if (const Graphics::Material* m = MaterialFor(0)) return m->RenderQueue();
    return Renderer::RenderQueue();
}

Math::Bounds MeshRenderer::Bounds() const {
    if (!gameObject) return {};
    const auto& t = gameObject->transform;
    if (!mesh) return Math::Bounds(t.position(), { 0.0f, 0.0f, 0.0f });
    const Math::Mat4 model = Math::Mat4::Translation(t.position())
                           * t.rotation().ToMat4()
                           * Math::Mat4::Scale(t.scale());
    return mesh->GetBounds().Transformed(model);
}

Math::Rect MeshRenderer::WorldBounds() const {
    const Math::Bounds b = Bounds();
    const Math::Vec3 mn = b.Min(), sz = b.Size();
    return Math::Rect{ mn.x, mn.y, sz.x, sz.y };
}

void MeshRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !mesh) return;
    // Дренить накопленные спрайт/линия батчи ПЕРЕД нашим raw draw - сохраняем
    // painter-order внутри прохода (всё что отсортировано до нас уже на экране).
    ctx.FlushBatches();

    // Per-draw MODEL matrix (Unity MeshRenderer): TRS объекта. Шейдер меша
    // (built-in Mesh/SimpleLit / кастомный) умножает позицию на u_Model.
    // Сбрасываем в identity после, чтобы не утекло в последующие батчи/меши.
    // model = T * R * S (column-major: применяется как T*(R*(S*vert))). T/R/S
    // берутся world-эвалюированными (как в SpriteBatch); для иерархии с parent-
    // rotation + non-uniform child-scale TRS-декомпозиция не воспроизводит точную
    // накопленную матрицу - но это существующая конвенция движка, и для root/
    // props (доминирующий MeshRenderer-кейс) точно.
    const Math::Mat4 model =
        Math::Mat4::Translation(gameObject->RenderPosition(ctx.renderAlpha))
        * gameObject->RenderRotation(ctx.renderAlpha).ToMat4()
        * Math::Mat4::Scale(gameObject->transform.scale());
    Graphics::SetModelMatrix(model);

    const uint32_t subMeshes = mesh->SubMeshCount();
    if (subMeshes == 1 && materials.empty() && !material) {
        mesh->Draw();                       // материал, вшитый в сам Mesh
    } else {
        for (uint32_t i = 0; i < subMeshes; ++i)
            if (Graphics::Material* m = MaterialFor(i)) mesh->DrawSubMesh(i, *m);
    }
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

} // namespace Fire2D
