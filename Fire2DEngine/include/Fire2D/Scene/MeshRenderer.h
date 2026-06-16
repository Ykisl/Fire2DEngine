#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Renderer.h"

#include <memory>

namespace Fire2D::Graphics {
class Mesh;
}

namespace Fire2D {

// Generic mesh-renderer (Unity MeshRenderer-parity). Не-батчируемый: на Render
// сперва FlushBatches() (дренит спрайты/линии, накопленные ДО его sort-позиции),
// затем рисует свой Mesh через inherited material (или mesh-baked material, если
// в Material::sharedMaterial-стиле).
//
// Использование:
//   auto* mr     = AddComponent<MeshRenderer>();
//   mr->mesh     = Graphics::Primitives::Quad(...);
//   mr->material = std::make_shared<Graphics::Material>(myShader);
//   // sortingLayer/sortingOrder/material->renderQueue - как у любого Renderer'а.
//
// Заменяет legacy GameObject::OnRender путь "храню Mesh+Material, рисую в
// OnRender()": в новой модели рендер - это Renderer-компонент с собственной
// сорт-позицией в общем sorted-проходе Scene::Render.
class FIRE2D_EXPORT MeshRenderer : public Renderer {
public:
    std::shared_ptr<Graphics::Mesh> mesh;
    // material - наследуется от Renderer (shared_ptr<Material>).

    // Пустой мировой AABB - hint culling'у "не cull'ить, не знаю границ".
    // Конкретные использования (voxel chunks, single-mesh props) могут override.
    Math::Rect WorldBounds() const override { return Math::Rect{}; }

    void Render(Graphics::RenderContext& ctx) override;
};

} // namespace Fire2D
