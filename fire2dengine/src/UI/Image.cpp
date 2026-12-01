#include "Fire2D/UI/Image.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/UI/RectTransform.h"

namespace Fire2D::UI {

void Image::Render(RectTransform& rt, GraphicContext& ctx) {
    if (!IsEnabled() || !ctx.HasSprites()) return;

    Graphics::Sprite s;
    s.texture  = texture ? texture : Graphics::Texture::White();
    s.position = rt.position();
    s.size     = rt.size();
    s.origin   = rt.pivot;
    s.rotation = rt.rotation();   // Quat (full 3D, Unity-parity)
    s.color    = color;
    s.uvRect   = uvRect;
    s.flipX    = flipX;
    s.flipY    = flipY;
    s.perspectiveStrength = perspectiveStrength;
    ctx.Sprites()->Draw(s);
}

} // namespace Fire2D::UI
