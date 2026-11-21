#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Scene/Renderer.h"

#include <memory>
#include <vector>

namespace Fire2D::Graphics {
class Mesh;
class Model;
}

namespace Fire2D {

// Generic mesh-renderer (Unity MeshRenderer-parity). Не-батчируемый: на Render
// сперва FlushBatches() (дренит спрайты/линии, накопленные ДО его sort-позиции),
// затем рисует свой Mesh с u_Model = TRS объекта.
//
// Использование:
//   auto* mr     = AddComponent<MeshRenderer>();
//   mr->mesh     = Graphics::Primitives::LitSphere(0.5f);
//   mr->material = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
//
// Импортированная модель (.fmesh) - меш + материалы по сабмешам одной строкой:
//   mr->SetModel(*Assets::LoadModel("fres://Models/Ship"));
//
// Материалы (Unity sharedMaterials): сабмеш i рисуется materials[i]; если
// materials пуст или materials[i] == null - общим `material`. Без материала
// сабмеш не рисуется. sortingLayer/sortingOrder - как у любого Renderer'а.
// Очередь рендерера - наименьшая из материалов сабмешей; сабмеши рисуются по
// очереди своего материала (непрозрачные, затем полупрозрачные - SubMeshOrder.h).
class FIRE2D_EXPORT MeshRenderer : public Renderer {
public:
    std::shared_ptr<Graphics::Mesh> mesh;
    std::vector<std::shared_ptr<Graphics::Material>> materials;   // по сабмешам
    // material - наследуется от Renderer: fallback для всех сабмешей.

    // mesh + materials из импортированной модели (материалы - общие с кэшем).
    void SetModel(const Graphics::Model& model);

    // Материал сабмеша i (materials[i], иначе material). Может быть null.
    Graphics::Material* MaterialFor(uint32_t subMeshIndex) const;

    // Мировая матрица объекта в позе кадра (Unity Renderer.localToWorldMatrix):
    // TRS RenderPosition/RenderRotation при Graphics::RenderAlpha() - как у отрисовки.
    Math::Mat4 LocalToWorldMatrix() const;

    // Мировой AABB: bounds меша, преобразованные TRS объекта в позе отрисовки
    // (Unity Renderer.bounds). Пустой меш - нулевой бокс в позиции объекта.
    Math::Bounds Bounds() const;
    // Всегда есть - Bounds() (контракт Renderer, по нему отсекает Scene::Render).
    std::optional<Math::Bounds> WorldBounds() const override { return Bounds(); }

    int  RenderQueue() const override;
    void Render(Graphics::RenderContext& ctx) override;
    void RenderShadowCaster(float renderAlpha) override;
    bool CanCastShadows() const override;
    void RenderDepthNormals(float renderAlpha) override;
    bool CanRenderDepthNormals() const override;

private:
    std::vector<std::shared_ptr<Graphics::Material>> m_ShadowCasters;   // по сабмешам
    std::vector<std::shared_ptr<Graphics::Material>> m_DepthNormals;    // по сабмешам
    std::vector<uint32_t> m_DrawOrder;

    // TRS объекта в позе кадра (RenderPosition/RenderRotation при alpha) -
    // одна матрица и для u_Model, и для Bounds().
    Math::Mat4 ModelMatrix(float alpha) const;
};

} // namespace Fire2D
