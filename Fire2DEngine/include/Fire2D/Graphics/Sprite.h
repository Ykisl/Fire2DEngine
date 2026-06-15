#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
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
    // SpriteBatch для Unity-like 3D pipeline (Phase 1) - opaque depth-sort,
    // perspective-камера, voxel/Minecraft модуль в будущем. Default z=0 -
    // backward compat (Vec3{x,y,0}). Vec2 -> Vec3 implicit-conv доступен через
    // explicit Vec3{vec2} ctor; Scene::Render передаёт Vec3 напрямую.
    Vec3  position = { 0.0f, 0.0f, 0.0f };
    Vec2  size     = { 1.0f, 1.0f };
    Vec2  origin   = { 0.5f, 0.5f };
    float rotation = 0.0f; // радианы - Z-axis (in-plane / "roll")
    Fire2D::Color color = Fire2D::Color::White();
    Rect          uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }; // sub-region в текстуре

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

    // --- Pseudo-3D rotation ----------------------------------------------
    // Вращение спрайта в 3D-пространстве с cheap perspective projection
    // обратно в 2D. CPU-side в SpriteBatch::Draw - никаких изменений
    // шейдеров. Используется для эффектов "card flip", "coin spin",
    // "наклон карты", "leaning boss" и т.п.
    //
    //   yaw   - вращение вокруг Y-оси (вертикальная) - "карта переворачивается".
    //           На π/2 (90°) спрайт виден ребром (≈ невидим); на π - задняя
    //           сторона (текстура mirror'ена; для разных лиц карты - меняй
    //           texture на переходе).
    //   pitch - вращение вокруг X-оси (горизонтальная) - "наклон вперёд".
    //   rotation (Z) - in-plane spin (как было).
    //
    // perspectiveStrength: 0 = orthographic (паралл. проекция, "плоский" поворот),
    //   >0 = perspective. Типично 0.5..1.5 - приятный card-flip эффект.
    //   factor = 1 / (1 + z * perspectiveStrength). z = depth после 3D-rotate.
    //
    // Order: yaw → pitch → roll (Z) → translate → perspective.
    //
    // Fast path: если pitch == 0 && yaw == 0 - SpriteBatch использует 2D
    // путь без extra ALU; не плати за фичу когда не используешь.
    float pitch = 0.0f;
    float yaw   = 0.0f;
    float perspectiveStrength = 1.0f;
};

} // namespace Fire2D::Graphics
