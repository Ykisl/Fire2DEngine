#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Text/FontBinary.h"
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
                     " != expected " + std::to_string(kFontBinaryVersion));
        return nullptr;
    }
    if (header.atlasWidth == 0 || header.atlasHeight == 0 || header.glyphCount == 0) {
        FIRE2D_ERROR("Font: .fnt has empty atlas or glyph table");
        return nullptr;
    }

    const size_t glyphBytes  = (size_t)header.glyphCount * sizeof(FontBinaryGlyph);
    const size_t atlasBytes  = (size_t)header.atlasWidth * (size_t)header.atlasHeight;
    const size_t expectBytes = sizeof(header) + glyphBytes + atlasBytes;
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
        FontGlyph g;
        g.u0 = fg.u0; g.v0 = fg.v0;
        g.u1 = fg.u1; g.v1 = fg.v1;
        g.w  = fg.w;  g.h  = fg.h;
        g.xoff = fg.xoff; g.yoff = fg.yoff;
        g.xadvance = fg.xadvance;
        glyphs[fg.codepoint] = g;
    }

    // Atlas R8 → RGBA8 (1,1,1,alpha) — стандартный sprite shader умножит
    // color * (1,1,1,alpha). Для SDF .a — distance, шейдер делает smoothstep.
    const uint8_t* r8 = p + sizeof(header) + glyphBytes;
    std::vector<uint8_t> rgba((size_t)header.atlasWidth * header.atlasHeight * 4);
    for (size_t i = 0; i < atlasBytes; ++i) {
        rgba[i*4 + 0] = 255;
        rgba[i*4 + 1] = 255;
        rgba[i*4 + 2] = 255;
        rgba[i*4 + 3] = r8[i];
    }

    TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Linear;
    opts.magFilter = RHI::TextureFilter::Linear;
    opts.wrapU     = RHI::TextureWrap::ClampToEdge;
    opts.wrapV     = RHI::TextureWrap::ClampToEdge;
    // Fontc пишет UV в GL Y-up convention (v0=bottom, v1=top); атлас flipY
    // при загрузке. Поэтому flipY=true.
    opts.flipY     = true;
    auto atlas = Texture::FromPixels(rgba.data(), header.atlasWidth, header.atlasHeight,
                                      RHI::PixelFormat::RGBA8, opts);
    if (!atlas) {
        FIRE2D_ERROR("Font: failed to create atlas texture from .fnt");
        return nullptr;
    }

    auto font = std::shared_ptr<Font>(new Font());
    font->m_Atlas      = std::move(atlas);
    font->m_BaseSize   = header.pixelSize;
    font->m_Ascent     = header.ascent;
    font->m_Descent    = header.descent;
    font->m_LineGap    = header.lineGap;
    font->m_Glyphs     = std::move(glyphs);
    font->m_IsSdf      = (header.flags & kFontFlag_SDF) != 0;
    font->m_SdfPadding = header.sdfPadding;
    return font;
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
