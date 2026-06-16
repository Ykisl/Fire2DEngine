#include "Fire2D/Scene/SpriteRenderer.h"

#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Scene/GameObject.h"

#include <cmath>

namespace Fire2D {
using namespace Math;

void SpriteRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !texture) return;

    // Vec3 - z carries для Unity-like 3D pipeline (opaque depth-sort, perspective
    // camera). Под legacy 2D z=0 - визуально идентично прежнему поведению.
    // RenderPosition/RenderRotation дают body-интерполированную позу (invariant #7).
    const Vec3 wpos = gameObject->RenderPosition(ctx.renderAlpha);
    const Vec2 wsc  = gameObject->transform.scale();

    Graphics::Sprite s;
    s.texture  = texture;
    s.position = wpos;
    s.size     = { size.x * wsc.x, size.y * wsc.y };
    s.rotation = gameObject->RenderRotation(ctx.renderAlpha);
    s.origin   = origin;
    s.color    = color;
    s.uvRect   = uvRect;
    s.flipX    = flipX;
    s.flipY    = flipY;
    s.pitch    = pitch;
    s.yaw      = yaw;
    s.perspectiveStrength = perspectiveStrength;
    s.excludeFromPostFx   = excludeFromPostFx;
    s.occluderAlphaTest   = occluderAlphaTest;
    s.material            = material;   // inherited from Renderer; flush-key in batch

    ctx.Sprites().Draw(s);
}

Math::Rect SpriteRenderer::WorldBounds() const {
    // Контракт пустой геометрии: нет текстуры → пустой Rect (zero-area). Cull-хук
    // (отложен в v1) трактует zero-area как "нет геометрии". Иначе - консервативный
    // круг радиуса = диагональ world-size вокруг позиции: покрывает ЛЮБОЙ origin в
    // [0,1] и любой rotation (loose, но никогда не отсекает видимое).
    if (!texture || !gameObject) return Math::Rect{};
    const Vec3 p  = gameObject->transform.position();
    const Vec2 sc = gameObject->transform.scale();
    const Vec2 ws = { size.x * sc.x, size.y * sc.y };
    const float r = std::sqrt(ws.x * ws.x + ws.y * ws.y);
    return Math::Rect{ p.x - r, p.y - r, 2.0f * r, 2.0f * r };
}

} // namespace Fire2D
