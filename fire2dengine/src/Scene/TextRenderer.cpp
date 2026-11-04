#include "Fire2D/Scene/TextRenderer.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/UI/Text/RichText.h"

#include <cmath>
#include <vector>

namespace Fire2D {

namespace {

// Рамка вёрстки (пространство объекта) → мировой AABB по позиции и масштабу.
Math::Rect ToWorld(const Math::Rect& r, Math::Vec3 pos, float sx, float sy) {
    float x0 = pos.x + r.x * sx, x1 = pos.x + (r.x + r.width) * sx;
    float y0 = pos.y + r.y * sy, y1 = pos.y + (r.y + r.height) * sy;
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    return { x0, y0, x1 - x0, y1 - y0 };
}

} // namespace

Math::Rect TextRenderer::WorldBounds() const {
    if (!gameObject || !font || text.empty()) return {};
    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, color, fontSize, richText, lines);
    UI::TextLayoutSettings ls;
    ls.fontSize = fontSize; ls.alignH = alignH; ls.alignV = alignV;
    std::vector<UI::GlyphQuad> quads;
    const auto res = UI::LayoutText(*font, lines, ls, quads);
    const Math::Vec3 s = gameObject->transform.scale();
    return ToWorld(res.bounds, gameObject->transform.position(), s.x, s.y);
}

void TextRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !gameObject || !font || text.empty() || fontSize <= 0.0f) return;
    if (font->BaseSize() <= 0.0f) return;

    const Math::Vec3 pos = gameObject->RenderPosition(ctx.renderAlpha);
    const Math::Quat rot = gameObject->RenderRotation(ctx.renderAlpha);
    const Math::Vec3 scl = gameObject->transform.scale();

    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, color, fontSize, richText, lines);

    UI::TextLayoutSettings ls;
    ls.fontSize = fontSize;
    ls.alignH   = alignH;
    ls.alignV   = alignV;

    // Привязка пиксельного шрифта к пиксельной сетке ортокамеры. Нужна
    // осевая картинка: ни текст, ни камера не повёрнуты, масштаб равномерный.
    const Graphics::BaseCamera* cam = ctx.camera;
    const bool axisAligned = std::fabs(rot.w) > 0.99999f;
    if (pixelSnap && font->IsPixel() && cam && axisAligned &&
        cam->projectionType == Graphics::BaseCamera::ProjectionType::Orthographic &&
        std::fabs(cam->Rotation().w) > 0.99999f && cam->ViewportHeight() > 0 &&
        scl.x > 0.0f && scl.x == scl.y) {
        const Math::Rect vb  = cam->VisibleWorldBounds();
        const float      upp = vb.height / float(cam->ViewportHeight());   // мировых единиц на пиксель
        ls.unitsPerPixel = upp / scl.x;
        ls.pixelOrigin   = { (vb.x - pos.x) / scl.x, (vb.y - pos.y) / scl.y };
    }

    std::vector<UI::GlyphQuad> quads;
    UI::LayoutText(*font, lines, ls, quads);
    if (quads.empty()) return;

    if (font->Type() != Graphics::FontType::Sdf) {
        auto& batch = ctx.Sprites();
        for (const auto& g : quads) {
            const Math::Vec3 local{ (g.rect.x + g.rect.width * 0.5f) * scl.x,
                                    (g.rect.y + g.rect.height * 0.5f) * scl.y, 0.0f };
            const Math::Vec3 world = pos + rot * local;
            Graphics::Sprite sp;
            sp.texture  = font->PageTexture(g.page);
            sp.position = world;
            sp.size     = { g.rect.width * scl.x, g.rect.height * scl.y };
            sp.origin   = { 0.5f, 0.5f };
            sp.rotation = rot;
            sp.color    = g.color;
            sp.uvRect   = g.uv;
            batch.Draw(sp);
        }
        return;
    }

    // SDF: свой батч (SDF_Text шейдер), поворот вокруг Z.
    SDFTextBatch* tb = ctx.Text();
    if (!tb) return;
    const float angle = 2.0f * std::atan2(rot.z, rot.w);
    const float c = std::cos(angle), s = std::sin(angle);
    for (const auto& g : quads) {
        const float lx = (g.rect.x + g.rect.width * 0.5f) * scl.x;
        const float ly = (g.rect.y + g.rect.height * 0.5f) * scl.y;
        SDFTextQuad q;
        q.texture    = font->PageTexture(g.page);
        q.position   = { pos.x + lx * c - ly * s, pos.y + lx * s + ly * c };
        q.size       = { g.rect.width * scl.x, g.rect.height * scl.y };
        q.origin     = { 0.5f, 0.5f };
        q.color      = g.color;
        q.uvRect     = g.uv;
        q.weight     = g.bold ? 0.10f : 0.0f;
        q.italicSkew = g.italic ? g.rect.height * scl.y * 0.268f : 0.0f;
        q.rotation   = angle;
        tb->Draw(q);
    }
}

} // namespace Fire2D
