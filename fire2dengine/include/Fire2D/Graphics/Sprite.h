#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

#include <memory>

namespace Fire2D::Graphics {
using namespace Math;

class Material;

// Простейший спрайт: текстура + трансформ + цвет + область UV.
// Мировая точка привязки - position. origin задаёт, где в спрайте эта
// точка находится в нормализованных координатах [0..1]:
//   (0, 0)   - нижний-левый угол,
//   (0.5, 0.5) - центр (по умолчанию),
//   (1, 1)   - верхний-правый.
struct Sprite {
    std::shared_ptr<Texture> texture;
    // Кастомный материал (Unity SpriteRenderer.material). null → встроенный
    // Sprite-шейдер (дефолт). На стандартном sprite vertex-layout (pos/uv/color);
    // движок ставит built-in'ы (u_ViewProj/u_Time/...) + текстуру спрайта в
    // _MainTex; a_Pos = world-позиция (батч строит world-space quad'ы) - VS может
    // прокинуть её варьингом. Flush-key батча (отдельный draw call на смене).
    std::shared_ptr<Material> material;
    // Post-fx occluder per-pixel ("маска по рендеру"): когда true И спрайт -
    // occluder (excludeFromPostFx) И материал встроенный (material==null), маска
    // следует alpha спрайта (ALPHA_TEST discard) вместо всего quad'а. С кастомным
    // material per-pixel определяет твой шейдер сам (discard прозрачных). См.
    // SpriteRenderer::occluderAlphaTest.
    bool  occluderAlphaTest = false;
    // Sprite mid-world position. Z carries through to vertex.position.z в
    // SpriteBatch для Unity-like 3D pipeline - opaque depth-sort, perspective-
    // камера, voxel/Minecraft модуль в будущем. Default z=0 - backward compat.
    Vec3  position = { 0.0f, 0.0f, 0.0f };
    Vec2  size     = { 1.0f, 1.0f };
    Vec2  origin   = { 0.5f, 0.5f };

    // --- Full 3D rotation (Quat, Unity-parity) ------------------------------
    // Поворот спрайта в 3D-пространстве. SpriteBatch применяет Quat к каждому
    // углу через `Quat * Vec3` (CPU-side, без custom-шейдеров). perspectiveStrength
    // даёт cheap perspective divide для card-flip / coin-spin / tilt эффектов.
    //
    // Источник rotation - typically transform.rotation() (SpriteRenderer/Image
    // копирует Quat напрямую). Для 2D-игры по дефолту identity → fast path
    // (zero ALU overhead). Для pure-Z rotation (2D player aim, sprite spin) -
    // detected fast path с дешёвыми cos/sin прямо из Quat-компонент.
    //
    // Идиомы game-кода:
    //   transform.SetRotation2D(angleRad)              // 2D player aim (Z-axis)
    //   transform.SetRotation(Quat::AngleAxis(yawDeg, Vec3{0,1,0}))  // card flip
    //   transform.SetRotation(Quat::Euler(0, 0, 45))   // 45° по Z (degrees)
    Quat  rotation = Quat::Identity();

    Fire2D::Color color = Fire2D::Color::White();
    Rect          uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }; // sub-region в текстуре, top-down, как PNG: (0,0) - левый ВЕРХНИЙ угол картинки

    // Runtime mirror (Unity-style). НЕ трогает texture/uvRect - просто свапает
    // U/V границы при сборке quad'а. Удобно для "герой смотрит влево/вправо":
    //   sr->flipX = (velocity.x < 0);
    bool flipX = false;
    bool flipY = false;

    // Post-fx occluder: помеченный спрайт пишет occluder-stencil-бит в scene-
    // проходе → исключается из fullscreen post-эффекта (передний solid-террейн
    // остаётся чётким "поверх воды"). Партиционирует батч (flush-key). См.
    // PostFxMask / OccluderStencil.
    // NB: метит ВЕСЬ quad (fixed-function stencil, без alpha-теста) - для
    // НЕПРОЗРАЧНЫХ/прямоугольных окклюдеров. У спрайта с прозрачными краями
    // вокруг него будет прямоугольный "no-effect" ореол (per-alpha окклюзия
    // требовала бы alpha-тест pass, что сломало бы no-shader-change инвариант).
    bool excludeFromPostFx = false;

    // perspectiveStrength: 0 (ДЕФОЛТ) = настоящая world-space 3D-геометрия -
    // углы строятся в мире (position + rotation*offset, реальный per-vertex Z),
    // перспективу/foreshorten даёт сама камера (u_ViewProj) - нужна ПЕРСПЕКТИВНАЯ
    // камера (Unity SpriteRenderer). Под ORTHO большие rotated-квады клипаются по
    // depth (|world.z|>1). >0 = LEGACY camera-agnostic CPU fake-divide
    // `1/(1 + rotatedZ * ps)` для дешёвого card-flip под ORTHO (плоский Z, НЕ
    // учитывает поворот камеры). Только если rotation имеет X/Y компоненты;
    // для pure-Z/identity fast-path не нужен.
    float perspectiveStrength = 0.0f;
};

} // namespace Fire2D::Graphics
