#include "Fire2D/Scene/TextRenderer.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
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

// Наклон верхних вершин курсивного SDF-глифа (SDFTextBatch: top.x += skew).
float ItalicSkew(const UI::GlyphQuad& g, float scaleY) {
    return g.italic ? g.rect.height * scaleY * 0.268f : 0.0f;
}

} // namespace

void TextRenderer::Layout(const UI::TextLayoutSettings& settings, std::vector<UI::GlyphQuad>& quads) const {
    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, color, fontSize, richText, lines);
    UI::TextLayoutSettings ls = settings;
    ls.fontSize = fontSize;
    ls.alignH   = alignH;
    ls.alignV   = alignV;
    UI::LayoutText(*font, lines, ls, quads);
}

std::optional<Math::Bounds> TextRenderer::WorldBounds() const {
    if (!gameObject) return std::nullopt;
    const float      alpha = Graphics::RenderAlpha();
    const Math::Vec3 pos   = gameObject->RenderPosition(alpha);
    if (!font || text.empty() || fontSize <= 0.0f || font->BaseSize() <= 0.0f)
        return Math::Bounds(pos, { 0.0f, 0.0f, 0.0f });
    // Пиксельный шрифт с привязкой: масштаб глифов (целое число пикселей экрана
    // на пиксель шрифта, минимум 1:1) и сдвиг Render выбирает по камере - без
    // камеры честной рамки нет, такой текст не отсекается.
    if (pixelSnap && font->IsPixel()) return std::nullopt;

    std::vector<UI::GlyphQuad> quads;
    Layout({}, quads);
    if (quads.empty()) return Math::Bounds(pos, { 0.0f, 0.0f, 0.0f });

    const Math::Quat rot = gameObject->RenderRotation(alpha);
    const Math::Vec3 scl = gameObject->transform.scale();
    const bool sdf = font->Type() == Graphics::FontType::Sdf;
    // SDF лежит в плоскости z = 0 и крутится только вокруг Z (как в Render).
    const float angle = 2.0f * std::atan2(rot.z, rot.w);
    const float c = std::cos(angle), sn = std::sin(angle);

    std::optional<Math::Bounds> b;
    auto add = [&](Math::Vec3 p) {
        if (b) b->Encapsulate(p); else b = Math::Bounds(p, { 0.0f, 0.0f, 0.0f });
    };
    for (const auto& g : quads) {
        const float x0 = g.rect.x * scl.x, x1 = (g.rect.x + g.rect.width) * scl.x;
        const float y0 = g.rect.y * scl.y, y1 = (g.rect.y + g.rect.height) * scl.y;
        const float skew = sdf ? ItalicSkew(g, scl.y) : 0.0f;
        const Math::Vec2 corners[4] = { { x0, y0 }, { x1, y0 }, { x1 + skew, y1 }, { x0 + skew, y1 } };
        for (const Math::Vec2& l : corners) {
            if (sdf) add({ pos.x + l.x * c - l.y * sn, pos.y + l.x * sn + l.y * c, 0.0f });
            else     add(pos + rot * Math::Vec3{ l.x, l.y, 0.0f });
        }
    }
    return b;
}

void TextRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || !gameObject || !font || text.empty() || fontSize <= 0.0f) return;
    if (font->BaseSize() <= 0.0f) return;

    const Math::Vec3 pos = gameObject->RenderPosition(ctx.renderAlpha);
    const Math::Quat rot = gameObject->RenderRotation(ctx.renderAlpha);
    const Math::Vec3 scl = gameObject->transform.scale();

    UI::TextLayoutSettings ls;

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
    Layout(ls, quads);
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
    UI::SDFTextBatch* tb = ctx.Text();
    if (!tb) return;
    const float angle = 2.0f * std::atan2(rot.z, rot.w);
    const float c = std::cos(angle), s = std::sin(angle);
    for (const auto& g : quads) {
        const float lx = (g.rect.x + g.rect.width * 0.5f) * scl.x;
        const float ly = (g.rect.y + g.rect.height * 0.5f) * scl.y;
        UI::SDFTextQuad q;
        q.texture    = font->PageTexture(g.page);
        q.position   = { pos.x + lx * c - ly * s, pos.y + lx * s + ly * c };
        q.size       = { g.rect.width * scl.x, g.rect.height * scl.y };
        q.origin     = { 0.5f, 0.5f };
        q.color      = g.color;
        q.uvRect     = g.uv;
        q.weight     = g.bold ? 0.10f : 0.0f;
        q.italicSkew = ItalicSkew(g, scl.y);
        q.rotation   = angle;
        tb->Draw(q);
    }
}

} // namespace Fire2D
