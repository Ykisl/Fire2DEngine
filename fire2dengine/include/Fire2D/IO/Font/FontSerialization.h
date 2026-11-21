#pragma once

#include "Fire2D/IO/Font/FontData.h"
#include "Fire2D/IO/Font/Layout/FntFlags.h"
#include "Fire2D/IO/Font/Layout/FntGlyph.h"
#include "Fire2D/IO/Font/Layout/FntHeader.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// Запечённый шрифтовой ассет (.fnt) <-> IO::FontData. Единственное место, которое
// знает раскладку файла: движок читает, импортёр (Fire2DFontc) пишет. Только
// заголовки - тул без движка.
//
//   IO::FontData font;
//   if (!IO::ReadFontData(std::move(bytes), font, &error)) ...   // атлас без копии
//   std::vector<uint8_t> file = IO::WriteFontData(font);
//
// Раскладка (little-endian, packed; структуры - Layout/):
//
//   FntHeader   header;                         (64 байта)
//   FntGlyph    glyphs[glyphCount];             (44 байта: + page)
//   FntKerning  kerning[kerningCount];
//   FntAtlasRef atlases[atlasRefCount];         (заимствованные страницы 1..N)
//   char        strings[stringPoolSize];        (пути атласов)
//   uint8_t     atlas[atlasWidth * atlasHeight * bpp];   свой атлас
//               (страница 0; bpp = 4 при kFntFlag_RGBA, иначе 1 - R8;
//               0 x 0 - все глифы из заимствованных атласов)

namespace Fire2D::IO {

inline constexpr char     kFntBinaryMagic[8] = { 'F', '2', 'D', 'F', 'N', 'T', '_', '_' };
inline constexpr uint32_t kFntBinaryVersion  = 3;

// Байты начинаются с магии запечённого шрифта.
inline bool IsSerializedFont(const void* data, std::size_t size) {
    return data && size >= sizeof(FntHeader) && std::memcmp(data, kFntBinaryMagic, 8) == 0;
}

namespace detail {

// Всё, кроме пикселей своего атласа (их место в файле - atlasOffset, размер -
// out.atlasTexture.LevelBytes(0)); false - причина в error.
inline bool ReadFontTables(const uint8_t* p, std::size_t size, FontData& out, std::size_t& atlasOffset,
                           std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedFont(p, size)) return fail("not a cooked font (no F2DFNT header)");
    FntHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.version != kFntBinaryVersion)
        return fail(".fnt version " + std::to_string(h.version) + " != expected " +
                    std::to_string(kFntBinaryVersion) + " - re-cook the font with the current Fire2DFontc");
    if (h.type > kFntType_Bitmap)
        return fail(".fnt has unknown type " + std::to_string(h.type) +
                    " - re-cook the font with the current Fire2DFontc");

    const bool        own        = h.atlasWidth > 0 && h.atlasHeight > 0;
    const bool        rgba       = (h.flags & kFntFlag_RGBA) != 0;
    if (h.atlasWidth > 65536 || h.atlasHeight > 65536) return fail(".fnt atlas is larger than 65536 px");
    const std::size_t glyphBytes = std::size_t(h.glyphCount) * sizeof(FntGlyph);
    const std::size_t kernBytes  = std::size_t(h.kerningCount) * sizeof(FntKerning);
    const std::size_t refBytes   = std::size_t(h.atlasRefCount) * sizeof(FntAtlasRef);
    const std::size_t atlasBytes = own ? std::size_t(h.atlasWidth) * h.atlasHeight * (rgba ? 4 : 1) : 0;
    const std::size_t expect     = sizeof h + glyphBytes + kernBytes + refBytes + h.stringPoolSize + atlasBytes;
    if (size < expect)
        return fail(".fnt truncated (expected " + std::to_string(expect) + ", got " + std::to_string(size) + ")");

    out = FontData{};
    out.type       = Graphics::FontType(h.type);
    out.baseSize   = h.pixelSize;
    out.ascent     = h.ascent;
    out.descent    = h.descent;
    out.lineGap    = h.lineGap;
    out.pixel      = (h.flags & kFntFlag_Pixel) != 0;
    out.sdfPadding = h.sdfPadding;

    std::size_t off = sizeof h;
    out.characters.resize(h.glyphCount);
    for (auto& c : out.characters) {
        FntGlyph g;
        std::memcpy(&g, p + off, sizeof g);
        off += sizeof g;
        c.codepoint      = g.codepoint;
        c.glyph.u0       = g.u0;   c.glyph.v0 = g.v0;
        c.glyph.u1       = g.u1;   c.glyph.v1 = g.v1;
        c.glyph.w        = g.w;    c.glyph.h  = g.h;
        c.glyph.xoff     = g.xoff; c.glyph.yoff = g.yoff;
        c.glyph.xadvance = g.xadvance;
        c.glyph.page     = g.page;
    }
    out.kerning.resize(h.kerningCount);
    for (auto& k : out.kerning) {
        FntKerning fk;
        std::memcpy(&fk, p + off, sizeof fk);
        off += sizeof fk;
        k = { fk.first, fk.second, fk.amount };
    }
    const char* pool = reinterpret_cast<const char*>(p + off + refBytes);
    out.spriteAtlases.resize(h.atlasRefCount);
    for (auto& a : out.spriteAtlases) {
        FntAtlasRef r;
        std::memcpy(&r, p + off, sizeof r);
        off += sizeof r;
        if (std::size_t(r.pathOffset) + r.pathLength > h.stringPoolSize)
            return fail(".fnt atlas reference points outside the string pool");
        a.path.assign(pool + r.pathOffset, r.pathLength);
        a.width  = r.width;
        a.height = r.height;
    }
    off += h.stringPoolSize;

    // Флаг RGBA читается и без своего атласа - запись вернёт те же байты.
    out.atlasTexture.format = rgba ? TextureFormat::RGBA8 : TextureFormat::R8;
    if (own) {
        out.atlasTexture.width    = h.atlasWidth;
        out.atlasTexture.height   = h.atlasHeight;
        out.atlasTexture.mipCount = 1;
    }
    atlasOffset = off;
    return true;
}

} // namespace detail

// Чтение с копией пикселей атласа (байты остаются у вызывающего).
inline bool ReadFontData(const void* data, std::size_t size, FontData& out, std::string* error = nullptr) {
    const auto* p = static_cast<const uint8_t*>(data);
    std::size_t atlasOffset = 0;
    if (!detail::ReadFontTables(p, size, out, atlasOffset, error)) return false;
    if (out.HasOwnAtlas())
        out.atlasTexture.storage.assign(p + atlasOffset, p + atlasOffset + out.atlasTexture.LevelBytes(0));
    return out.IsValid(error);
}

// Чтение с передачей буфера файла: пиксели атласа остаются на месте (без копии).
inline bool ReadFontData(std::vector<uint8_t>&& bytes, FontData& out, std::string* error = nullptr) {
    std::size_t atlasOffset = 0;
    if (!detail::ReadFontTables(bytes.data(), bytes.size(), out, atlasOffset, error)) return false;
    if (out.HasOwnAtlas()) {
        out.atlasTexture.storage    = std::move(bytes);
        out.atlasTexture.dataOffset = atlasOffset;
    }
    return out.IsValid(error);
}

// Запись (данные IsValid); пустой вектор - данные битые (причина в error).
inline std::vector<uint8_t> WriteFontData(const FontData& data, std::string* error = nullptr) {
    if (!data.IsValid(error)) return {};
    const bool own = data.HasOwnAtlas();

    std::string pool;
    std::vector<FntAtlasRef> refs;
    for (const auto& a : data.spriteAtlases) {
        FntAtlasRef r{};
        r.width      = a.width;
        r.height     = a.height;
        r.pathOffset = uint32_t(pool.size());
        r.pathLength = uint32_t(a.path.size());
        pool += a.path;
        refs.push_back(r);
    }

    FntHeader h{};
    std::memcpy(h.magic, kFntBinaryMagic, sizeof h.magic);
    h.version        = kFntBinaryVersion;
    h.atlasWidth     = own ? data.atlasTexture.width : 0;
    h.atlasHeight    = own ? data.atlasTexture.height : 0;
    h.pixelSize      = data.baseSize;
    h.ascent         = data.ascent;
    h.descent        = data.descent;
    h.lineGap        = data.lineGap;
    h.glyphCount     = uint32_t(data.characters.size());
    h.flags          = (data.atlasTexture.format == TextureFormat::RGBA8 ? kFntFlag_RGBA : 0u) |
                       (data.pixel ? kFntFlag_Pixel : 0u);
    h.sdfPadding     = data.sdfPadding;
    h.kerningCount   = uint32_t(data.kerning.size());
    h.type           = data.type == Graphics::FontType::Sdf ? kFntType_Sdf : kFntType_Bitmap;
    h.atlasRefCount  = uint32_t(refs.size());
    h.stringPoolSize = uint32_t(pool.size());

    std::vector<uint8_t> out;
    auto put = [&](const void* src, std::size_t n) {
        const auto* c = static_cast<const uint8_t*>(src);
        out.insert(out.end(), c, c + n);
    };
    put(&h, sizeof h);
    for (const auto& c : data.characters) {
        FntGlyph g{};
        g.codepoint = c.codepoint;
        g.u0 = c.glyph.u0;     g.v0 = c.glyph.v0;
        g.u1 = c.glyph.u1;     g.v1 = c.glyph.v1;
        g.w  = c.glyph.w;      g.h  = c.glyph.h;
        g.xoff = c.glyph.xoff; g.yoff = c.glyph.yoff;
        g.xadvance = c.glyph.xadvance;
        g.page     = c.glyph.page;
        put(&g, sizeof g);
    }
    for (const auto& k : data.kerning) {
        const FntKerning fk{ k.first, k.second, k.amount };
        put(&fk, sizeof fk);
    }
    if (!refs.empty()) put(refs.data(), refs.size() * sizeof(FntAtlasRef));
    if (!pool.empty()) put(pool.data(), pool.size());
    if (own) {
        const auto level = data.atlasTexture.Level(0);
        put(level.data(), level.size());
    }
    return out;
}

} // namespace Fire2D::IO
