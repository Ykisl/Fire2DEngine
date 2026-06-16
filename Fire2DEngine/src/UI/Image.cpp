#include "Fire2D/UI/Image.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/UI/RectTransform.h"

namespace Fire2D {

void Image::Render(RectTransform& rt, GraphicContext& ctx) {
    if (!IsEnabled() || !ctx.spriteBatch) return;

    Graphics::Sprite s;
    s.texture  = texture ? texture : Graphics::Texture::White();
    s.position = rt.position();
    s.size     = rt.size();
    s.origin   = rt.pivot;
    s.rotation = rt.rotation();
    s.color    = color;
    s.uvRect   = uvRect;
    s.flipX    = flipX;
    s.flipY    = flipY;
    s.pitch    = pitch;
    s.yaw      = yaw;
    s.perspectiveStrength = perspectiveStrength;
    ctx.spriteBatch->Draw(s);
}

} // namespace Fire2D
