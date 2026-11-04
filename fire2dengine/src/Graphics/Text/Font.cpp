#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Text/FontBinary.h"
#include "Fire2D/Graphics/SpriteAtlas.h"
#include "Fire2D/Core/Log.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace Fire2D::Graphics {

namespace {

std::vector<uint8_t> ReadFile(std::string_view path) {
    std::ifstream f(std::string(path), std::ios::binary | std::ios::ate);
    if (!f) return {};
    const std::streamsize size = f.tellg();
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf((size_t)size);
    if (!f.read((char*)buf.data(), size)) return {};
    return buf;
}

} // namespace

std::shared_ptr<Font> Font::FromFile(std::string_view path, float /*pixelSize*/) {
    auto data = ReadFile(path);
    if (data.empty()) {
        FIRE2D_ERROR(std::string("Font::FromFile: cannot read '") + std::string(path) + "'");
        return nullptr;
    }
    return FromMemory(data.data(), data.size(), /*ignored*/ 0.0f);
}

std::shared_ptr<Font> Font::FromMemory(const void* data, size_t size, float /*pixelSize*/) {
    if (!data || size < sizeof(FontBinaryHeader)) {
        FIRE2D_ERROR("Font: .fnt blob too small");
        return nullptr;
    }
    const uint8_t* p = static_cast<const uint8_t*>(data);

    FontBinaryHeader header;
    std::memcpy(&header, p, sizeof(header));

    if (std::memcmp(header.magic, kFontBinaryMagic, 8) != 0) {
        FIRE2D_ERROR("Font: .fnt magic mismatch");
        return nullptr;
    }
    if (header.version != kFontBinaryVersion) {
        FIRE2D_ERROR("Font: .fnt version " + std::to_string(header.version) +
                     " != expected " + std::to_string(kFontBinaryVersion) +
                     " - re-cook the font with the current Fire2DFontc");
        return nullptr;
    }
    if (header.type > kFontType_Bitmap) {
        FIRE2D_ERROR("Font: .fnt has unknown type " + std::to_string(header.type) +
                     " - re-cook the font with the current Fire2DFontc");
        return nullptr;
    }
    const bool ownAtlas = header.atlasWidth > 0 && header.atlasHeight > 0;
    if (header.glyphCount == 0 || (!ownAtlas && header.atlasRefCount == 0)) {
        FIRE2D_ERROR("Font: .fnt has no glyphs or no glyph pixels");
        return nullptr;
    }
    if (header.type == kFontType_Sdf && (!ownAtlas || header.atlasRefCount > 0)) {
        FIRE2D_ERROR("Font: SDF .fnt must have its own atlas and no sprite atlases");
        return nullptr;
    }

    const bool   rgbaAtlas   = (header.flags & kFontFlag_RGBA) != 0;
    const size_t glyphBytes  = (size_t)header.glyphCount * sizeof(FontBinaryGlyph);
    const size_t kernBytes   = (size_t)header.kerningCount * sizeof(FontBinaryKerning);
    const size_t refBytes    = (size_t)header.atlasRefCount * sizeof(FontBinaryAtlasRef);
    const size_t texels      = (size_t)header.atlasWidth * (size_t)header.atlasHeight;
    const size_t atlasBytes  = texels * (rgbaAtlas ? 4 : 1);
    const size_t expectBytes = sizeof(header) + glyphBytes + kernBytes + refBytes +
                               header.stringPoolSize + atlasBytes;
    if (size < expectBytes) {
        FIRE2D_ERROR("Font: .fnt truncated (expected " + std::to_string(expectBytes) +
                     ", got " + std::to_string(size) + ")");
        return nullptr;
    }

    // --- Glyph table ---
    std::unordered_map<uint32_t, FontGlyph> glyphs;
    glyphs.reserve(header.glyphCount);
    const uint8_t* gp = p + sizeof(header);
    for (uint32_t i = 0; i < header.glyphCount; ++i) {
        FontBinaryGlyph fg;
        std::memcpy(&fg, gp + i * sizeof(FontBinaryGlyph), sizeof(FontBinaryGlyph));
        if (fg.page > header.atlasRefCount || (fg.page == 0 && !ownAtlas && fg.w > 0)) {
            FIRE2D_ERROR("Font: .fnt glyph " + std::to_string(fg.codepoint) + " has no page " +
                         std::to_string(fg.page));
            return nullptr;
        }
        FontGlyph g;
        g.u0 = fg.u0; g.v0 = fg.v0;
        g.u1 = fg.u1; g.v1 = fg.v1;
        g.w  = fg.w;  g.h  = fg.h;
        g.xoff = fg.xoff; g.yoff = fg.yoff;
        g.xadvance = fg.xadvance;
        g.page = fg.page;
        glyphs[fg.codepoint] = g;
    }

    // --- Kerning ---
    std::unordered_map<uint64_t, float> kerning;
    kerning.reserve(header.kerningCount);
    const uint8_t* kp = p + sizeof(header) + glyphBytes;
    for (uint32_t i = 0; i < header.kerningCount; ++i) {
        FontBinaryKerning k;
        std::memcpy(&k, kp + i * sizeof(FontBinaryKerning), sizeof(k));
        kerning[(uint64_t(k.first) << 32) | k.second] = k.amount;
    }

    // --- Заимствованные атласы (страницы 1..N) ---
    const uint8_t* rp   = kp + kernBytes;
    const char*    pool = reinterpret_cast<const char*>(rp + refBytes);
    std::vector<AtlasPage> atlases(header.atlasRefCount);
    for (uint32_t i = 0; i < header.atlasRefCount; ++i) {
        FontBinaryAtlasRef r;
        std::memcpy(&r, rp + i * sizeof(r), sizeof(r));
        if (size_t(r.pathOffset) + r.pathLength > header.stringPoolSize || r.width == 0 || r.height == 0) {
            FIRE2D_ERROR("Font: .fnt atlas reference " + std::to_string(i) + " is broken");
            return nullptr;
        }
        atlases[i].path.assign(pool + r.pathOffset, r.pathLength);
        atlases[i].width  = r.width;
        atlases[i].height = r.height;
    }

    const bool pixel = (header.flags & kFontFlag_Pixel) != 0;
    auto font = std::shared_ptr<Font>(new Font());
    font->m_Type       = FontType(header.type);
    font->m_BaseSize   = header.pixelSize;
    font->m_Ascent     = header.ascent;
    font->m_Descent    = header.descent;
    font->m_LineGap    = header.lineGap;
    font->m_Glyphs     = std::move(glyphs);
    font->m_IsPixel    = pixel;
    font->m_IsColored  = rgbaAtlas || !atlases.empty();
    font->m_SdfPadding = header.sdfPadding;
    font->m_Kerning    = std::move(kerning);
    font->m_Atlases    = std::move(atlases);
    font->m_Pages.resize(1 + font->m_Atlases.size());
    if (!ownAtlas) return font;

    // Свой атлас: RGBA как есть; R8 → RGBA8 (1,1,1,alpha) - стандартный sprite
    // shader умножит color * (1,1,1,alpha). Для SDF .a - distance, шейдер делает smoothstep.
    const uint8_t* src = reinterpret_cast<const uint8_t*>(pool) + header.stringPoolSize;
    std::vector<uint8_t> rgba(texels * 4);
    if (rgbaAtlas) {
        std::memcpy(rgba.data(), src, atlasBytes);
    } else {
        for (size_t i = 0; i < texels; ++i) {
            rgba[i*4 + 0] = 255;
            rgba[i*4 + 1] = 255;
            rgba[i*4 + 2] = 255;
            rgba[i*4 + 3] = src[i];
        }
    }

    // Пиксельный шрифт - Nearest: при целочисленном масштабе каждый texel
    // глифа ложится ровно на N x N пикселей экрана, без размытия.
    TextureOptions opts;
    opts.minFilter = pixel ? RHI::TextureFilter::Nearest : RHI::TextureFilter::Linear;
    opts.magFilter = pixel ? RHI::TextureFilter::Nearest : RHI::TextureFilter::Linear;
    opts.wrapU     = RHI::TextureWrap::ClampToEdge;
    opts.wrapV     = RHI::TextureWrap::ClampToEdge;
    // stb_truetype rasterize'ит атлас top-down - это и есть engine convention.
    // RHI слой сам адаптирует под GL (flip on upload).
    auto atlas = Texture::FromPixels(rgba.data(), header.atlasWidth, header.atlasHeight,
                                      RHI::PixelFormat::RGBA8, opts);
    if (!atlas) {
        FIRE2D_ERROR("Font: failed to create atlas texture from .fnt");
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
