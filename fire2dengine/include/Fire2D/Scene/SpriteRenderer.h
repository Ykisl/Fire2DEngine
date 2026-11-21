#pragma once

#include "Renderer.h"
#include "Fire2D/Graphics/AtlasSprite.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Rect.h"

#include <memory>

namespace Fire2D::Graphics { class Material; struct Sprite; }

namespace Fire2D {
using namespace Math;

// Компонент-рендерер спрайта. Аналог SpriteRenderer в Unity.
//
// Пример:
//   void OnStart() override {
//       auto* sr  = AddComponent<SpriteRenderer>();
//       sr->texture = Assets::LoadTexture("fres://Sprites/Hero");
//       sr->size    = { 1.0f, 1.0f };
//       sr->color   = { 1, 1, 1, 1 };
//   }
//
// Если enabled == false или texture == nullptr - объект не рисуется.
class FIRE2D_EXPORT SpriteRenderer : public Renderer {
public:
    std::shared_ptr<Graphics::Texture> texture;

    // material (Unity SpriteRenderer.material) - НАСЛЕДУЕТСЯ от Renderer. null →
    // встроенный Sprite-шейдер (поведение не меняется). Игра ставит свои uniform'ы
    // через material->SetX(). color/flipX/flipY/origin/uvRect продолжают работать.
    // Batch-break на смене материала (отдельный draw call - для единичных
    // спецспрайтов это ок; НЕ делай уникальный материал на каждый спрайт).
    // Контракт шейдера:
    //  - СТАНДАРТНЫЙ sprite vertex-layout: VS-входы POSITION/TEXCOORD0/COLOR
    //    (= Vertex, Phase 1 миграции - `float3 pos : POSITION`). Иной layout
    //    (напр. SDF-text с weight, или float2 pos) → битая геометрия.
    //  - Движковые built-in'ы доступны (u_ViewProj/u_Time/...).
    //  - _MainTex движок ставит САМ каждый кадр = текстура этого спрайта (держит
    //    strong-ref). НЕ задавай _MainTex вручную; общий sprite-материал пинит
    //    последнюю отрисованную им текстуру.
    //  - a_Pos = WORLD-позиция (батч строит world-space quad'ы) - VS прокидывает
    //    её варьингом, FS сравнивает world.y с поверхностью и т.п. ТОЛЬКО на
    //    pure-Z rotation fast-path; с general 3D Quat (X/Y components) a_Pos
    //    спроецирован perspective-divide'ом.
    //  - Material::SetPostFxOccluder(true) на sprite-материале тоже метит спрайт
    //    occluder'ом (как excludeFromPostFx) - см. post-fx occluder mask.

    Vec2  size    = { 1.0f, 1.0f };  // базовый размер в мировых единицах
    Vec2  origin  = { 0.5f, 0.5f };  // pivot: (0,0)=bottom-left, (0.5,0.5)=center
    Color color   = Color::White();
    Rect  uvRect  = { 0.0f, 0.0f, 1.0f, 1.0f }; // sub-region в текстуре, top-down, как PNG: (0,0) - левый ВЕРХНИЙ угол картинки

    // Runtime mirror (Unity-style SpriteRenderer.flipX/flipY). Свапает UV
    // при отрисовке - texture не модифицируется, никаких side-effects на
    // transform/scale/детей. Идиома: `sr->flipX = (velocity.x < 0);`
    bool flipX = false;
    bool flipY = false;

    // Post-fx occluder (Unity-style flag): спрайт исключается из fullscreen
    // post-эффекта - пишет occluder-stencil-бит в scene-проходе, post-шейдер
    // через _PostFxMask возвращает по нему нетронутую сцену. Идиома: передний
    // solid-террейн `sr->excludeFromPostFx = true;` остаётся чётким поверх воды.
    // NB: по умолчанию метит ВЕСЬ quad (без alpha-теста). Для per-pixel ("маски
    // по рендеру") - occluderAlphaTest ниже.
    bool excludeFromPostFx = false;

    // Per-pixel occluder mask ("маска по рендеру", opt-in). Когда true И спрайт
    // помечен excludeFromPostFx И БЕЗ кастомного material - occluder-маска (и
    // отрисовка) следует alpha спрайта: движок рисует occluder ALPHA_TEST-
    // вариантом Sprite-шейдера (discard при alpha<0.5), discard'нутые фрагменты
    // не пишут occluder-stencil → маска по форме спрайта, без прямоугольного
    // ореола вокруг прозрачных краёв. Цена: цвет окклюдера тоже становится alpha-
    // tested (жёсткие края) - норм для cutout-террейна. С КАСТОМНЫМ material флаг
    // игнорируется: per-pixel определяет твой шейдер сам (`discard` прозрачных
    // фрагментов - отброшенный фрагмент не пишет stencil). default false =
    // whole-quad (дёшево, shader-agnostic).
    bool occluderAlphaTest = false;

    // Sprite rotation - полный 3D берётся из transform.rotation() (Quat).
    // Идиомы:
    //   transform.SetRotation2D(angleRad)                     // 2D player aim (Z)
    //   transform.SetRotation(Quat::Euler(0, 0, 45))          // 45° по Z (deg)
    //   transform.SetRotation(Quat::AngleAxis(yawDeg, {0,1,0})) // card flip
    // SpriteBatch fast-path: identity / pure-Z (zero overhead). General 3D
    // Quat - cheap perspective divide через perspectiveStrength.
    //
    // perspectiveStrength - 0 (ДЕФОЛТ) = настоящая world-space 3D-геометрия;
    // foreshorten/perspective даёт сама камера (u_ViewProj) - нужна ПЕРСПЕКТИВНАЯ
    // камера. Под ORTHO-камерой rotated-квад идёт edge-on, и у БОЛЬШИХ спрайтов
    // (>~2 world units) corners могут клипаться по depth (|world.z|>1). Для дешёвого
    // screen-space card-flip/coin-spin под ortho - ps>0 (LEGACY camera-agnostic
    // fake-divide, плоский Z). Применяется только когда rotation имеет X/Y.
    float perspectiveStrength = 0.0f;

    // enabled / sortingLayer / sortingOrder / material - НАСЛЕДУЮТСЯ от Renderer.
    // Сорт Scene::Render: (sortingLayer, sortingOrder, transform.position.z OR
    // camera.customAxis dot pos). Stable_sort - равные ключи сохраняют instantiate.

    // --- Renderer overrides ---
    // Строит Graphics::Sprite из полей (RenderPosition/RenderRotation для body-
    // интерполяции) и кладёт в ctx.Sprites(). enabled==false / texture==null → skip.
    void Render(Graphics::RenderContext& ctx) override;
    // Точный мировой AABB quad'а в позе отрисовки (те же углы, что у батча:
    // Graphics::ComputeSpriteCorners). Без текстуры - бокс-точка в позиции.
    std::optional<Math::Bounds> WorldBounds() const override;

    // Удобный shortcut для sprite из atlas'а - копирует texture + uvRect
    // и подгоняет origin под pivot спрайта. size остаётся за пользователем
    // (атлас знает pixel size; world size зависит от sr.size в meters).
    void SetSprite(const Graphics::AtlasSprite& s) {
        texture = s.texture;
        uvRect  = s.uvRect;
        origin  = s.pivot;
    }

private:
    // Graphics::Sprite из полей в позе кадра (RenderPosition/RenderRotation при
    // alpha) - общий для Render и WorldBounds.
    Graphics::Sprite MakeSprite(float alpha) const;
};

} // namespace Fire2D
