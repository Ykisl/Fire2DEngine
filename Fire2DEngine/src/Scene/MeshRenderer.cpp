#include "Fire2D/Scene/MeshRenderer.h"

#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/RenderContext.h"

namespace Fire2D {

void MeshRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !mesh) return;
    // Дренить накопленные спрайт/линия батчи ПЕРЕД нашим raw draw - сохраняем
    // painter-order внутри прохода (всё что отсортировано до нас уже на экране).
    ctx.FlushBatches();
    if (material) mesh->Draw(*material);
    else          mesh->Draw();
}

} // namespace Fire2D
