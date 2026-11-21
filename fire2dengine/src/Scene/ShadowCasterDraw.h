#pragma once

#include "Fire2D/Scene/ShadowCastingMode.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Fire2D::Graphics {
class Material;
class Mesh;
}

namespace Fire2D::detail {

// Сабмеши меша в карту теней встроенным отбрасывателем (BuiltinShaders::
// ShadowCaster) - общий код MeshRenderer / SkinnedMeshRenderer. u_Model
// выставляет вызывающий.
//   - пропускаются сабмеши без материала и полупрозрачные (очередь >= 2500);
//   - двусторонний отбрасыватель - материал с `cull Off` или mode TwoSided;
//   - материал с ALPHA_TEST - вырез тени по его _MainTex / _Tint / _Cutoff;
//   - нужна раскладка VertexLit (иначе меш тени не отбрасывает).
// casterMaterials - материалы отбрасывателя на сабмеш, живут в рендерере.
void DrawShadowCasterSubMeshes(const Graphics::Mesh& mesh, ShadowCastingMode mode,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& casterMaterials);

// Может ли меш отбрасывать тень встроенным отбрасывателем (раскладка VertexLit).
bool CanCastShadowsWith(const Graphics::Mesh& mesh);

} // namespace Fire2D::detail
