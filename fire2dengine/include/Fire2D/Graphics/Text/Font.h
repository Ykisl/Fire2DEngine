#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Text/FontGlyph.h"
#include "Fire2D/Graphics/Texture.h"

#include <cstdint>
#include <memory>
#include <string_view>
#include <unordered_map>

namespace Fire2D::Graphics {

// Растровый или SDF шрифт. Атлас и метрики пекутся offline инструментом
// tools/Fire2DFontc и хранятся в .fnt-файле (см. Graphics/Text/FontBinary.h).
// В runtime движок только загружает blob, разворачивает glyph table и
// заливает atlas в GPU - никакого stb_truetype, никакой ttf-обработки.
//
// При рендере текста любого fontSize'а UI слой шкалирует glyph quads
// относительно baseSize, под который пёкся атлас.
class FIRE2D_EXPORT Font {
public:
    using Glyph = FontGlyph;

    // Загрузка .fnt-файла. pixelSize игнорируется - он определяется при bake.
    // Аргумент оставлен для симметрии с AssetManager::LoadFont (ключ кэша).
    static std::shared_ptr<Font> FromFile  (std::string_view path,
                                            float pixelSize = 64.0f);
    static std::shared_ptr<Font> FromMemory(const void* data, size_t size,
                                            float pixelSize = 64.0f);

    const FontGlyph* GetGlyph(uint32_t codepoint) const;

    float                          BaseSize()   const { return m_BaseSize; }
    // Метрики в пикселях при baseSize. Ascent > 0, Descent < 0 (как в stbtt).
    float                          Ascent()     const { return m_Ascent;   }
    float                          Descent()    const { return m_Descent;  }
    float                          LineGap()    const { return m_LineGap;  }
    float                          LineHeight() const { return m_Ascent - m_Descent + m_LineGap; }

    const std::shared_ptr<Texture>& Atlas()     const { return m_Atlas;    }

    // True если атлас - SDF (distance field), false если простой растер.
    // UI слой использует это для выбора шейдера (SDF_Text vs Sprite).
    bool  IsSdf()      const { return m_IsSdf;  }
    int   SdfPadding() const { return m_SdfPadding; }

    ~Font();

private:
    Font() = default;

    std::shared_ptr<Texture>                m_Atlas;
    std::unordered_map<uint32_t, FontGlyph> m_Glyphs;
    float                                   m_BaseSize   = 0.0f;
    float                                   m_Ascent     = 0.0f;
    float                                   m_Descent    = 0.0f;
    float                                   m_LineGap    = 0.0f;
    bool                                    m_IsSdf      = false;
    int                                     m_SdfPadding = 0;
};

} // namespace Fire2D::Graphics
