#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/UI/Graphic.h"
#include "Fire2D/UI/Text/TextLayout.h"   // TextAlign / VertAlign

#include <cstdint>
#include <memory>
#include <string>

namespace Fire2D::UI {

// UI текст. Кладётся как Component на GameObject с RectTransform.
// SDF-шрифт (FontType::Sdf) рисуется через sdfTextBatch (Text шейдер со
// smoothstep по distance), Bitmap - через обычный spriteBatch текстурой
// страницы глифа: глифы из атласа спрайтов идут его текстурой, поэтому текст и
// Image этого атласа батчатся вместе.
//
// Пиксельный шрифт (Font::IsPixel: Bitmap с filter nearest) при pixelSnap
// масштабируется целым числом пикселей экрана на пиксель шрифта и ставится на
// пиксельную сетку - чёткие буквы при любом режиме CanvasScaler; fontSize
// округляется до ближайшего такого размера. Кернинг шрифта применяется всегда.
// Мировой текст (над врагами, таблички) - компонент TextRenderer.
//
// Без word-wrap. Многострочный через `\n` или richText `<br>`.
//
// Rich text (включается флагом `richText`) - TMP-style инлайн-разметка:
//   <color=#FFAA00> ... </color>       цвет на участок (3/6/8 hex)
//   <color=#FFAA00FF> ... </color>     с alpha
//   <size=48> ... </size>              абсолютный pixel size
//   <size=+8> ... </size>              относительный (от текущего)
//   <b> ... </b>                       жирный: SDF - per-vertex weight, растр -
//                                       глиф повторяется со сдвигом на texel
//   <i> ... </i>                       italic через CPU-shear top vertices
//                                       (только SDF)
//   <br>                               перевод строки
// Теги вкладываются через стек (LIFO). Невалидные/незакрытые игнорируются.
class FIRE2D_EXPORT Text : public Graphic {
public:
    std::shared_ptr<Graphics::Font> font;
    std::string                     text;     // UTF-8
    Color                           color    = Color::White();
    float                           fontSize = 32.0f; // canvas px
    TextAlign                       alignH   = TextAlign::Left;
    VertAlign                       alignV   = VertAlign::Top;
    bool                            richText = false;
    // Пиксельные шрифты: целочисленный масштаб + привязка к пикселям экрана.
    bool                            pixelSnap = true;
    // SDF contour offset, in normalized distance units. Positive values thicken strokes.
    float                           sdfWeight = 0.0f;
    // Fit each line to its RectTransform using glyph advances and a trailing "...".
    bool                            ellipsize = false;

    void Render(RectTransform& rt, GraphicContext& ctx) override;
};

} // namespace Fire2D::UI
