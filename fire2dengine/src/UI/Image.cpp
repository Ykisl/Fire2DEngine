#include "Fire2D/UI/Image.h"

#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/UI/NineSlice.h"
#include "Fire2D/UI/RectTransform.h"

#include <algorithm>

namespace Fire2D::UI {

void Image::Render(RectTransform& rt, GraphicContext& ctx) {
    if (!IsEnabled() || !ctx.HasSprites()) return;

    const std::shared_ptr<Graphics::Texture> imageTexture = texture ? texture : Graphics::Texture::White();
    if (type == Type::Simple || border == Math::Vec4{}) {
        Graphics::Sprite s;
        s.texture  = imageTexture;
        s.position = rt.position();
        s.size     = rt.size();
        s.origin   = rt.pivot;
        s.rotation = rt.rotation();
        s.color    = color;
        s.uvRect   = uvRect;
        s.flipX    = flipX;
        s.flipY    = flipY;
        s.perspectiveStrength = perspectiveStrength;
        ctx.Sprites()->Draw(s);
        return;
    }

    const Math::Rect target = rt.GetRect();
    const Math::Vec2 sourcePixels = {
        std::max(1.0f, imageTexture->Width() * uvRect.width),
        std::max(1.0f, imageTexture->Height() * uvRect.height),
    };
    const float borderScale = ctx.referencePixelsPerUnit /
                              std::max(0.0001f, pixelsPerUnitMultiplier);
    const auto patches = MakeNineSlicePatches(target, uvRect, sourcePixels, border,
                                               borderScale, fillCenter);
    const Math::Vec3 pivot = rt.position();
    const Math::Quat rotation = rt.rotation();
    const Math::Vec2 pivot2{ pivot.x, pivot.y };

    for (const auto& patch : patches) {
        if (patch.target.width <= 0.0f || patch.target.height <= 0.0f) continue;
        Math::Vec2 local = patch.target.Center() - pivot2;
        if (flipX) local.x = -local.x;
        if (flipY) local.y = -local.y;

        Graphics::Sprite s;
        s.texture  = imageTexture;
        s.position = pivot + rotation * Math::Vec3{ local.x, local.y, 0.0f };
        s.size     = patch.target.Size();
        s.origin   = { 0.5f, 0.5f };
        s.rotation = rotation;
        s.color    = color;
        s.uvRect   = patch.uv;
        s.flipX    = flipX;
        s.flipY    = flipY;
        s.perspectiveStrength = perspectiveStrength;
        ctx.Sprites()->Draw(s);
    }
}

} // namespace Fire2D::UI
