#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/UI/Graphic.h"

#include <cstdint>
#include <memory>
#include <string>

namespace Fire2D {

enum class TextAlign : uint8_t { Left,   Center, Right };
enum class VertAlign : uint8_t { Top,    Middle, Bottom };

// UI текст. Кладётся как Component на GameObject с RectTransform.
// Если font.IsSdf() — рисуется через sdfTextBatch (Text шейдер со
// smoothstep по distance), иначе — через обычный spriteBatch (растер).
//
// Без word-wrap. Многострочный через `\n` или richText `<br>`.
//
// Rich text (включается флагом `richText`) — TMP-style инлайн-разметка:
//   <color=#FFAA00> ... </color>       цвет на участок (3/6/8 hex)
//   <color=#FFAA00FF> ... </color>     с alpha
//   <size=48> ... </size>              абсолютный pixel size
//   <size=+8> ... </size>              относительный (от текущего)
//   <b> ... </b>                       жирность через per-vertex SDF-weight
//                                       (только для SDF шрифтов)
//   <i> ... </i>                       italic через CPU-shear top vertices
//   <br>                               перевод строки
// Теги вкладываются через стек (LIFO). Невалидные/незакрытые игнорируются.
class FIRE2D_EXPORT Text : public Graphic {
public:
    std::shared_ptr<Graphics::Font> font;
    std::string                     text;     // UTF-8
    Math::Vec4                      color    = { 1.0f, 1.0f, 1.0f, 1.0f };
    float                           fontSize = 32.0f; // canvas px
    TextAlign                       alignH   = TextAlign::Left;
    VertAlign                       alignV   = VertAlign::Top;
    bool                            richText = false;

    void Render(RectTransform& rt, GraphicContext& ctx) override;
};

} // namespace Fire2D
