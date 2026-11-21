#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/SpriteAtlas.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Font/FontData.h"

#include <string>
#include <vector>

namespace Fire2D::Graphics {

std::shared_ptr<Font> Font::Create(const IO::FontData& data) {
    std::string why;
    if (!data.IsValid(&why)) {
        FIRE2D_ERROR("Font::Create: " + why);
        return nullptr;
    }

    auto font = std::shared_ptr<Font>(new Font());
    font->m_Type       = data.type;
    font->m_BaseSize   = data.baseSize;
    font->m_Ascent     = data.ascent;
    font->m_Descent    = data.descent;
    font->m_LineGap    = data.lineGap;
    font->m_IsPixel    = data.pixel;
    font->m_IsColored  = data.IsColored();
    font->m_SdfPadding = data.sdfPadding;
    font->m_Glyphs.reserve(data.characters.size());
    for (const auto& c : data.characters) font->m_Glyphs[c.codepoint] = c.glyph;
    font->m_Kerning.reserve(data.kerning.size());
    for (const auto& k : data.kerning) font->m_Kerning[(uint64_t(k.first) << 32) | k.second] = k.amount;
    font->m_Atlases.resize(data.spriteAtlases.size());
    for (std::size_t i = 0; i < data.spriteAtlases.size(); ++i) {
        font->m_Atlases[i].path   = data.spriteAtlases[i].path;
        font->m_Atlases[i].width  = data.spriteAtlases[i].width;
        font->m_Atlases[i].height = data.spriteAtlases[i].height;
    }
    font->m_Pages.resize(1 + font->m_Atlases.size());
    if (!data.HasOwnAtlas()) return font;

    // Свой атлас: RGBA как есть; R8 -> RGBA8 (1,1,1,alpha) - стандартный sprite
    // shader умножит color * (1,1,1,alpha). Для SDF .a - distance, шейдер делает smoothstep.
    const IO::TextureData& tex = data.atlasTexture;
    const auto             src = tex.Level(0);
    std::vector<uint8_t>   expanded;
    const void*            pixels = src.data();
    if (tex.format == IO::TextureFormat::R8) {
        expanded.resize(src.size() * 4);
        for (std::size_t i = 0; i < src.size(); ++i) {
            expanded[i * 4 + 0] = 255;
            expanded[i * 4 + 1] = 255;
            expanded[i * 4 + 2] = 255;
            expanded[i * 4 + 3] = src[i];
        }
        pixels = expanded.data();
    }

    // Пиксельный шрифт - Nearest: при целочисленном масштабе каждый texel
    // глифа ложится ровно на N x N пикселей экрана, без размытия.
    TextureOptions opts;
    opts.minFilter = data.pixel ? RHI::TextureFilter::Nearest : RHI::TextureFilter::Linear;
    opts.magFilter = data.pixel ? RHI::TextureFilter::Nearest : RHI::TextureFilter::Linear;
    opts.wrapU     = RHI::TextureWrap::ClampToEdge;
    opts.wrapV     = RHI::TextureWrap::ClampToEdge;
    // Атлас top-down - это и есть engine convention; RHI слой сам адаптирует
    // под GL (flip on upload).
    auto atlas = Texture::FromPixels(pixels, tex.width, tex.height, RHI::PixelFormat::RGBA8, opts);
    if (!atlas) {
        FIRE2D_ERROR("Font::Create: failed to create the atlas texture");
        return nullptr;
    }
    font->m_Pages[0] = std::move(atlas);
    return font;
}

const std::shared_ptr<Texture>& Font::PageTexture(uint32_t page) const {
    static const std::shared_ptr<Texture> kNone;
    return page < m_Pages.size() ? m_Pages[page] : kNone;
}

bool Font::BindAtlas(std::size_t i, std::shared_ptr<SpriteAtlas> atlas) {
    if (i >= m_Atlases.size()) {
        FIRE2D_ERROR("Font::BindAtlas: the font has no atlas #" + std::to_string(i));
        return false;
    }
    AtlasPage& page = m_Atlases[i];
    const std::shared_ptr<Texture> tex = atlas ? atlas->AtlasTexture() : nullptr;
    if (!tex) {
        FIRE2D_ERROR("Font::BindAtlas: atlas '" + page.path + "' has no texture");
        return false;
    }
    if (tex->Width() != page.width || tex->Height() != page.height) {
        FIRE2D_ERROR("Font::BindAtlas: the font was cooked against a " + std::to_string(page.width) + "x" +
                     std::to_string(page.height) + " atlas, but '" + page.path + "' is " +
                     std::to_string(tex->Width()) + "x" + std::to_string(tex->Height()) +
                     " - re-cook the font together with its atlas");
        return false;
    }
    m_Pages[1 + i] = tex;
    page.atlas     = std::move(atlas);
    return true;
}

bool Font::IsReady() const {
    for (const auto& a : m_Atlases)
        if (!a.atlas) return false;
    return true;
}

float Font::Kerning(uint32_t first, uint32_t second) const {
    if (m_Kerning.empty()) return 0.0f;
    auto it = m_Kerning.find((uint64_t(first) << 32) | second);
    return it != m_Kerning.end() ? it->second : 0.0f;
}

const FontGlyph* Font::GetGlyph(uint32_t codepoint) const {
    auto it = m_Glyphs.find(codepoint);
    if (it != m_Glyphs.end()) return &it->second;
    auto q = m_Glyphs.find('?');
    if (q != m_Glyphs.end()) return &q->second;
    return nullptr;
}

Font::~Font() = default;

} // namespace Fire2D::Graphics
