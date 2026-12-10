#include "Fire2D/Scene/SpriteRenderer.h"

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/SpriteCorners.h"
#include "Fire2D/Scene/GameObject.h"

#include <algorithm>

namespace Fire2D {
using namespace Math;

Graphics::Sprite SpriteRenderer::MakeSprite(float alpha) const {
    const Vec2 wsc = gameObject->transform.scale();
    const auto& texture = sprite->texture;

    Graphics::Sprite s;
    s.texture  = texture;
    s.position = gameObject->RenderPosition(alpha);
    s.size     = { size.x * wsc.x, size.y * wsc.y };
    s.rotation = gameObject->RenderRotation(alpha);
    s.origin   = sprite->pivot;
    s.color    = color;
    s.uvRect   = sprite->uvRect;
    if (texture && texture->IsNearestFiltered()) {
        // Полтекселя внутрь исключают выбор соседнего кадра атласа на границе UV.
        const float du = std::min(0.5f, s.uvRect.width * texture->Width() * 0.5f) / texture->Width();
        const float dv = std::min(0.5f, s.uvRect.height * texture->Height() * 0.5f) / texture->Height();
        s.uvRect.x += du;
        s.uvRect.y += dv;
        s.uvRect.width -= du * 2.0f;
        s.uvRect.height -= dv * 2.0f;
    }
    s.flipX    = flipX;
    s.flipY    = flipY;
    s.perspectiveStrength = perspectiveStrength;
    s.excludeFromPostFx   = excludeFromPostFx;
    s.occluderAlphaTest   = occluderAlphaTest;
    s.material            = material;
    return s;
}

void SpriteRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !sprite || !sprite->texture) return;
    ctx.Sprites().Draw(MakeSprite(ctx.renderAlpha));
}

std::optional<Math::Bounds> SpriteRenderer::WorldBounds() const {
    if (!gameObject) return std::nullopt;
    const float alpha = Graphics::RenderAlpha();
    if (!sprite || !sprite->texture)
        return Math::Bounds(gameObject->RenderPosition(alpha), { 0.0f, 0.0f, 0.0f });

    Vec3 c[4];
    Graphics::ComputeSpriteCorners(MakeSprite(alpha), c);
    Math::Bounds b(c[0], { 0.0f, 0.0f, 0.0f });
    for (int i = 1; i < 4; ++i) b.Encapsulate(c[i]);
    return b;
}

} // namespace Fire2D
