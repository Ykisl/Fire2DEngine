#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Text/FontGlyph.h"
#include "Fire2D/Graphics/Texture.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Fire2D::Graphics {

class SpriteAtlas;

// Тип шрифта (значения = kFontType_* в .fnt).
enum class FontType : uint8_t {
    Sdf    = 0,   // поле расстояний из TTF/OTF: любой размер, поворот, <b> толщиной
    Bitmap = 1,   // растр: свой атлас и/или глифы из атласов спрайтов
};

// Шрифт. Метрики, глифы и кернинг пекутся offline инструментом tools/Fire2DFontc
// и хранятся в .fnt (см. Graphics/Text/FontBinary.h); runtime только загружает
// blob.
//
// Страницы: глиф рисуется текстурой своей страницы. Страница 0 - собственный
// атлас шрифта (TTF / листы / BMFont / отдельные картинки, пиксели скопированы
// при куке); 1..N - заимствованные атласы спрайтов (пиксели не копируются,
// текстура общая со спрайтами). AssetManager::LoadFont загружает атласы и
// привязывает их (BindAtlas) - готовый к рисованию шрифт.
//
// При рендере текста любого fontSize'а Text / TextRenderer шкалируют glyph
// quads относительно baseSize, под который пёкся шрифт.
class FIRE2D_EXPORT Font {
public:
    using Glyph = FontGlyph;

    // Загрузка .fnt-файла. pixelSize игнорируется - он определяется при bake.
    // Аргумент оставлен для симметрии с AssetManager::LoadFont (ключ кэша).
    // Заимствованные атласы не грузятся - их привязывает AssetManager::LoadFont
    // (или BindAtlas вручную).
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

    // Sdf рисуется SDF_Text шейдером (SDFTextBatch), Bitmap - как спрайты.
    FontType Type()      const { return m_Type; }
    int   SdfPadding() const { return m_SdfPadding; }
    // Пиксельный шрифт: атлас Nearest, Text/TextRenderer масштабируют его
    // целочисленно и ставят глифы на пиксели экрана (pixelSnap).
    bool  IsPixel()    const { return m_IsPixel; }
    // Глифы со своими цветами (RGBA-атлас / атлас спрайтов) - цвет текста их
    // умножает. Иначе глиф белый и красится цветом текста целиком.
    bool  IsColored()  const { return m_IsColored; }

    // Сдвиг пера между first и second (пиксели при baseSize; 0 - нет пары).
    float Kerning(uint32_t first, uint32_t second) const;
    std::size_t KerningPairCount() const { return m_Kerning.size(); }

    // --- Страницы ---
    // Текстура страницы (FontGlyph::page): 0 - свой атлас (null, если все глифы
    // из атласов спрайтов), 1..N - атлас спрайтов (null до BindAtlas).
    const std::shared_ptr<Texture>& PageTexture(uint32_t page) const;
    std::size_t PageCount() const { return 1 + m_Atlases.size(); }

    // Заимствованные атласы: i-й - страница i + 1. Путь - от папки шрифта, без
    // расширения ("HudSprites", "../Sprites/Hud").
    std::size_t        AtlasCount() const { return m_Atlases.size(); }
    const std::string& AtlasReference(std::size_t i) const { return m_Atlases[i].path; }
    // Привязать загруженный атлас: шрифт рисуется его текстурой и держит атлас.
    // false (+ лог) - текстура не того размера, под который шрифт пёкся (атлас
    // изменили без перекука шрифта).
    bool BindAtlas(std::size_t i, std::shared_ptr<SpriteAtlas> atlas);
    const std::shared_ptr<SpriteAtlas>& BoundAtlas(std::size_t i) const { return m_Atlases[i].atlas; }
    // Все страницы на месте - можно рисовать.
    bool IsReady() const;

    ~Font();

private:
    Font() = default;

    struct AtlasPage {
        std::string                  path;
        uint32_t                     width = 0, height = 0;
        std::shared_ptr<SpriteAtlas> atlas;
    };

    std::vector<std::shared_ptr<Texture>>   m_Pages;     // [0] свой атлас, [1..] атласы спрайтов
    std::vector<AtlasPage>                  m_Atlases;
    FontType                                m_Type       = FontType::Sdf;
    std::unordered_map<uint32_t, FontGlyph> m_Glyphs;
    float                                   m_BaseSize   = 0.0f;
    float                                   m_Ascent     = 0.0f;
    float                                   m_Descent    = 0.0f;
    float                                   m_LineGap    = 0.0f;
    bool                                    m_IsPixel    = false;
    bool                                    m_IsColored  = false;
    int                                     m_SdfPadding = 0;
    std::unordered_map<uint64_t, float>     m_Kerning;   // (first << 32) | second
};

} // namespace Fire2D::Graphics
