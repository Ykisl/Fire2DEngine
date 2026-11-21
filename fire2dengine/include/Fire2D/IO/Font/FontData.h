#pragma once

#include "Fire2D/Graphics/Text/FontType.h"
#include "Fire2D/IO/Font/FontAtlasReference.h"
#include "Fire2D/IO/Font/FontCharacter.h"
#include "Fire2D/IO/Font/FontKerningPair.h"
#include "Fire2D/IO/Texture/TextureData.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// Шрифт на CPU - всё, что хранит шрифтовой ассет (Unity: данные font asset'а -
// метрики, таблица символов, кернинг, атласы). Её читает IO::ReadFontData и
// пишет импортёр (Fire2DFontc, IO::WriteFontData); из неё создаётся
// Graphics::Font::Create. Строится на любом потоке.
//
// Страницы: глиф рисуется текстурой своей страницы (FontGlyph::page). Страница 0 -
// свой атлас (atlasTexture: пиксели скопированы при импорте), 1..N - атласы
// спрайтов (spriteAtlases[page - 1]: пиксели не копируются, текстура общая).

namespace Fire2D::IO {

struct FontData {
    Graphics::FontType type = Graphics::FontType::Sdf;

    // Метрики строки - пиксели при baseSize (размер, под который пёкся шрифт).
    // Ascent > 0, descent < 0 (как в stbtt).
    float baseSize = 0.0f;
    float ascent   = 0.0f;
    float descent  = 0.0f;
    float lineGap  = 0.0f;

    bool    pixel      = false;   // пиксельный: Nearest, целый масштаб, привязка к пикселям экрана
    int32_t sdfPadding = 0;       // запас поля расстояний SDF-атласа, px (0 у растра)

    std::vector<FontCharacter>      characters;
    std::vector<FontKerningPair>    kerning;
    std::vector<FontAtlasReference> spriteAtlases;   // страницы 1..N

    // Страница 0 - свой атлас, один уровень, строки сверху вниз: R8 (покрытие или
    // расстояние SDF - глиф белый, красится цветом текста) или RGBA8 (свои цвета).
    // Без уровней (mipCount 0) - своих пикселей нет, все глифы из атласов спрайтов.
    TextureData atlasTexture;

    bool HasOwnAtlas() const { return atlasTexture.mipCount > 0; }
    // Глифы со своими цветами (RGBA-атлас / атласы спрайтов) - цвет текста их умножает.
    bool IsColored() const { return atlasTexture.format == TextureFormat::RGBA8 || !spriteAtlases.empty(); }

    // Тип известен, символы есть и не повторяются, у каждого глифа с пикселями
    // есть страница, свой атлас - R8 / RGBA8 в один уровень. false - причина в error.
    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const std::string& why) {
            if (error) *error = why;
            return false;
        };
        if (type != Graphics::FontType::Sdf && type != Graphics::FontType::Bitmap)
            return fail("unknown font type");
        if (characters.empty()) return fail("no characters");
        const bool own = HasOwnAtlas();
        if (!own && spriteAtlases.empty()) return fail("no glyph pixels (neither an own atlas nor sprite atlases)");
        if (type == Graphics::FontType::Sdf && (!own || !spriteAtlases.empty()))
            return fail("an SDF font must have its own atlas and no sprite atlases");
        if (own) {
            if (!atlasTexture.IsValid()) return fail("broken own atlas texture");
            if (atlasTexture.format != TextureFormat::R8 && atlasTexture.format != TextureFormat::RGBA8)
                return fail("own atlas must be R8 or RGBA8");
            if (atlasTexture.mipCount != 1 || atlasTexture.rowsBottomUp)
                return fail("own atlas must be one top-down level");
        }
        for (const auto& a : spriteAtlases)
            if (a.path.empty() || a.width == 0 || a.height == 0)
                return fail("sprite atlas reference without a path or size");
        std::vector<uint32_t> codepoints;
        codepoints.reserve(characters.size());
        for (const auto& c : characters) {
            const auto& g = c.glyph;
            if (g.page > spriteAtlases.size() || (g.page == 0 && !own && g.w > 0))
                return fail("glyph " + std::to_string(c.codepoint) + " has no page " + std::to_string(g.page));
            codepoints.push_back(c.codepoint);
        }
        std::sort(codepoints.begin(), codepoints.end());
        const auto dup = std::adjacent_find(codepoints.begin(), codepoints.end());
        if (dup != codepoints.end()) return fail("duplicate character " + std::to_string(*dup));
        return true;
    }
};

} // namespace Fire2D::IO
