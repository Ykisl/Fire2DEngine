#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"
#include "Fire2D/Scene/ShadowCastingMode.h"

#include <memory>
#include <optional>

namespace Fire2D::Graphics {
class Material;
class RenderContext;
}

namespace Fire2D {

// Базовый компонент-рендерер (Unity Renderer-parity). Владеет sort-полями и
// sharedMaterial; знает, как нарисовать себя в текущем проходе через Render(ctx).
//
// Конкретные наследники: SpriteRenderer, LineRenderer, ShapeRenderer,
// MeshRenderer, TextRenderer, TilemapRenderer. Scene использует RendererManager
// для активных рендереров: enabled-рендерер физически в списке менеджера,
// disabled - физически НЕ в нём. Scene::Render читает Active() напрямую
// (без dynamic_cast гейтинга в hot loop).
//
// **sortingLayer/sortingOrder живут ЗДЕСЬ** (Unity-parity: на рендерере, не на
// GameObject). Объект может нести несколько рендереров (напр. SpriteRenderer +
// LineRenderer), и каждый сортируется независимо по своим полям.
class FIRE2D_EXPORT Renderer : public Component, public IEnabled {
public:
    // Coarse bucket внутри сорта; меньше = дальше (Unity sortingLayerID).
    int sortingLayer = 0;
    // Fine-grain порядок внутри одного sortingLayer (Unity sortingOrder).
    int sortingOrder = 0;
    // Рендер-слой ВИДИМОСТИ (0..31), фильтруется BaseCamera::cullingMask
    // (Unity ~ Renderer.renderingLayerMask, расцеплено от физики - см.
    // RenderLayerMask.h). НЕ путать с sortingLayer (это порядок, не видимость).
    // Default 0 (RenderLayerMask::kDefault) + дефолтный cullingMask=all =>
    // рендерер виден всем камерам (byte-identical с прежним поведением).
    int renderLayer = 0;
    // Тени (Unity Renderer.shadowCastingMode / receiveShadows). Отбрасывают
    // рендереры, умеющие RenderShadowCaster (MeshRenderer, SkinnedMeshRenderer);
    // принимают - материалы освещаемых шейдеров (GetLight -> shadowAttenuation).
    ShadowCastingMode shadowCastingMode = ShadowCastingMode::On;
    bool              receiveShadows    = true;

    bool IsEnabled() const override { return m_Enabled; }

    // Unity-parity isActiveAndEnabled. true только если m_Enabled И
    // gameObject->IsActiveInHierarchy() (фактически "видим ли я в Active()").
    bool IsActiveAndEnabled() const;

    // Unity-parity SetEnabled. При смене значения фаерится
    // OnEnable()/OnDisable() и Renderer un/register'ится в RendererManager
    // сцены - НО только если gameObject->IsActiveInHierarchy(). На inactive
    // объекте флаг просто запоминается; register произойдёт при SetActive(true).
    void SetEnabled(bool v);
    void SetEnabledDeferred(bool v) override { m_Enabled = v; }

    virtual void OnEnable()  {}
    virtual void OnDisable() {}

    // Регистрирует Renderer в RendererManager сцены если enabled И GameObject
    // active в иерархии, фаерит OnEnable.
    void OnAttach() override;

    // Cascade-реакция: hierarchy-active state изменился. Если m_Enabled=true,
    // register/OnEnable либо OnDisable/unregister в зависимости от nowActive.
    // Если m_Enabled=false - no-op.
    void OnHierarchyActivityChanged(bool nowActive) override;

    // sharedMaterial - источник renderQueue (Unity Renderer.sharedMaterial).
    // null → дефолт типа (3000, Transparent). У SpriteRenderer это ещё и кастом-
    // шейдер спрайта; у Line/Shape - материал штриха; у Tilemap - не используется.
    std::shared_ptr<Graphics::Material> material;

    // Effective render queue: material ? material->RenderQueue() : 3000.
    // Наследник может переопределить (напр. фиксированный фон/overlay-queue).
    virtual int RenderQueue() const;

    // Мировой AABB того, что рисует Render() (Unity Renderer.bounds) - по нему
    // Scene::Render отсекает рендерер пирамидой видимости каждой камеры
    // (BaseCamera::frustumCulling). Должен покрывать ВСЮ геометрию в той же позе,
    // в какой её рисует Render (интерполированная RenderPosition/RenderRotation
    // при Graphics::RenderAlpha(), толщина линий, miter-углы): что не попало в
    // бокс, может пропасть у края экрана. Плоская геометрия - нулевая толщина
    // по своей оси; нет геометрии - бокс-точка в позиции объекта.
    // std::nullopt - границ нет, рендерер не отсекается никогда: UI-оверлей,
    // immediate-mode отрисовка, геометрия, зависящая от камеры.
    virtual std::optional<Math::Bounds> WorldBounds() const = 0;

    // Нарисовать себя в текущем проходе. Батчируемые рендереры (спрайт/линия)
    // пишут в ctx.Sprites()/ctx.Lines(); не-батчируемые (tilemap/mesh) сперва
    // ctx.FlushBatches(), затем свой draw. Вызывается ТОЛЬКО из Scene::Render
    // (никогда из Component-lifecycle цикла - Render не lifecycle-метод).
    virtual void Render(Graphics::RenderContext& ctx) = 0;

    // Нарисовать себя в карту теней (проход теней, Render::ShadowPass): камера
    // и константы прохода уже выставлены, рисовать встроенным отбрасывателем
    // (Graphics::BuiltinShaders::ShadowCaster). Дефолт - тени нет (спрайты,
    // линии, UI). shadowCastingMode проверяет проход.
    virtual void RenderShadowCaster(float renderAlpha) { (void)renderAlpha; }
    virtual bool CanCastShadows() const { return false; }

    // Нарисовать непрозрачные сабмеши в буфер глубины и нормалей камеры (проход
    // до opaque, Render::DepthNormalsPass - по нему считается экранный AO):
    // встроенным BuiltinShaders::DepthNormals. Дефолт - не рисуется (спрайты,
    // линии, UI): такой рендерер не затеняет соседей и сам не затеняется.
    virtual void RenderDepthNormals(float renderAlpha) { (void)renderAlpha; }
    virtual bool CanRenderDepthNormals() const { return false; }

protected:
    Renderer() = default;

private:
    friend class Scene; // Scene::PurgeDestroyed unregister'ит руками

    void RegisterIntoManager();
    void UnregisterFromManager();

    bool m_Enabled    = true;
    bool m_Registered = false;
};

} // namespace Fire2D
