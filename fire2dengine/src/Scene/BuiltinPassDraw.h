#pragma once

#include "Fire2D/Graphics/ShaderLightMode.h"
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

// Сабмеши меша в служебном проходе движка - общий код MeshRenderer /
// SkinnedMeshRenderer. u_Model выставляет вызывающий.
//   - у шейдера материала свой pass этого LightMode (ShadowCaster / DepthNormals) -
//     сабмеш рисуется им (любая раскладка вершин, его cull и keyword'ы материала);
//     свой ShadowCaster отбрасывает тень и у полупрозрачного материала;
//   - иначе встроенный шейдер: пропускаются сабмеши без материала и полупрозрачные
//     (очередь >= 2500); двусторонний вариант - материал с `cull Off` (или
//     forceTwoSided); ALPHA_TEST - вырез по его _MainTex / _Tint / _Cutoff; нужна
//     раскладка VertexLit.
// passMaterials - материалы встроенного прохода на сабмеш, живут в рендерере.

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
// Участвует ли меш в проходе mode: подходит встроенному или у материала
// какого-то сабмеша свой pass этого LightMode.
bool CanDrawEnginePass(const Graphics::Mesh& mesh, Graphics::ShaderLightMode mode,
                       const std::function<Graphics::Material*(uint32_t)>& materialFor);

} // namespace Fire2D::detail
