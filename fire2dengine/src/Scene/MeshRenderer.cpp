#include "Fire2D/Scene/MeshRenderer.h"

#include "Fire2D/Graphics/GraphicsContext.h"   // SetModelMatrix
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void MeshRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !mesh) return;
    // Дренить накопленные спрайт/линия батчи ПЕРЕД нашим raw draw - сохраняем
    // painter-order внутри прохода (всё что отсортировано до нас уже на экране).
    ctx.FlushBatches();

    // Per-draw MODEL matrix (Unity MeshRenderer): TRS объекта. Шейдер меша
    // (built-in Mesh / кастомный) умножает позицию на u_Model. Сбрасываем в
    // identity после, чтобы не утекло в последующие батчи/меши.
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
    if (material) mesh->Draw(*material);
    else          mesh->Draw();
    Graphics::SetModelMatrix(Math::Mat4::Identity());
}

} // namespace Fire2D
