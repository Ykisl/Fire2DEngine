#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"

#include <memory>

namespace Fire2D::Graphics {
class Material;
class RenderContext;
}

namespace Fire2D {

// Базовый компонент-рендерер (Unity Renderer-parity). Владеет sort-полями и
// sharedMaterial; знает, как нарисовать себя в текущем проходе через Render(ctx).
//
// Конкретные наследники: SpriteRenderer, LineRenderer, ShapeRenderer,
// TilemapRenderer (и будущий MeshRenderer). Scene::Render собирает ВСЕ Renderer-
// компоненты сцены (полиморфно, без спецкейса SpriteRenderer), партиционирует по
// RenderQueue() (Opaque < 2500 / Transparent >= 2500), сортирует каждый бакет по
// (sortingLayer, sortingOrder, depthKey) и вызывает Render(ctx) в порядке сорта.
//
// **sortingLayer/sortingOrder живут ЗДЕСЬ** (Unity-parity: на рендерере, не на
// GameObject). Объект может нести несколько рендереров (напр. SpriteRenderer +
// LineRenderer), и каждый сортируется независимо по своим полям.
class FIRE2D_EXPORT Renderer : public Component, public IEnabled {
public:
    // Coarse bucket внутри сорта; меньше = дальше (Unity sortingLayerID).
    int  sortingLayer = 0;
    // Fine-grain порядок внутри одного sortingLayer (Unity sortingOrder).
    int  sortingOrder = 0;
    // Свой enabled-флаг (Unity-parity: Renderer наследует Component напрямую,
    // НЕ Behaviour - у Renderer/Collider/Rigidbody/ParticleSystem в Unity
    // отдельные `enabled` поля, не через Behaviour). IEnabled-mixin даёт
    // единообразный гейт в Scene::Update/Render через dynamic_cast<IEnabled*>.
    bool enabled = true;
    bool IsEnabled() const override { return enabled; }

    // sharedMaterial - источник renderQueue (Unity Renderer.sharedMaterial).
    // null → дефолт типа (3000, Transparent). У SpriteRenderer это ещё и кастом-
    // шейдер спрайта; у Line/Shape - материал штриха; у Tilemap - не используется.
    std::shared_ptr<Graphics::Material> material;

    // Effective render queue: material ? material->RenderQueue() : 3000.
    // Наследник может переопределить (напр. фиксированный фон/overlay-queue).
    virtual int RenderQueue() const;

    // Мировой AABB рендерера - для frustum-culling. Сам cull-хук в v1 ОТЛОЖЕН
    // (Scene его не вызывает), но контракт обязателен, чтобы будущий culling мог
    // на него опереться. Пустая геометрия → degenerate Rect (см. наследников).
    virtual Math::Rect WorldBounds() const = 0;

    // Нарисовать себя в текущем проходе. Батчируемые рендереры (спрайт/линия)
    // пишут в ctx.Sprites()/ctx.Lines(); не-батчируемые (tilemap/mesh) сперва
    // ctx.FlushBatches(), затем свой draw. Вызывается ТОЛЬКО из Scene::Render
    // (никогда из Component-lifecycle цикла - Render не lifecycle-метод).
    virtual void Render(Graphics::RenderContext& ctx) = 0;

protected:
    Renderer() = default;
};

} // namespace Fire2D
