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

// Сабмеши меша встроенным шейдером служебного прохода - общий код MeshRenderer /
// SkinnedMeshRenderer. u_Model выставляет вызывающий.
//   - пропускаются сабмеши без материала и полупрозрачные (очередь >= 2500);
//   - двусторонний вариант - материал с `cull Off` (или forceTwoSided);
//   - материал с ALPHA_TEST - вырез по его _MainTex / _Tint / _Cutoff;
//   - нужна раскладка VertexLit (иначе меш в проход не попадает).
// passMaterials - материалы прохода на сабмеш, живут в рендерере.

// Карта теней (Render::ShadowPass): BuiltinShaders::ShadowCaster, TwoSided - mode.
void DrawShadowCasterSubMeshes(const Graphics::Mesh& mesh, ShadowCastingMode mode,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials);

// Глубина и нормали камеры (Render::DepthNormalsPass): BuiltinShaders::DepthNormals.
void DrawDepthNormalsSubMeshes(const Graphics::Mesh& mesh,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials);

// Подходит ли меш для встроенных служебных проходов (раскладка VertexLit).
bool CanDrawBuiltinPassWith(const Graphics::Mesh& mesh);

} // namespace Fire2D::detail
