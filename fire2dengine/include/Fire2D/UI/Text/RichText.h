#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace Fire2D::UI {

// Один символ строки с применёнными стилями. Производится парсером
// rich-text разметки; читается Text::Render для построения SDF/Sprite quad'ов.
struct StyledChar {
    std::uint32_t codepoint;
    Color         color;
    float         fontSize;
    bool          bold   = false;
    bool          italic = false;
};

// Строка styled char'ов. maxFontSize хранится отдельно для line-height логики
// (в смешанных строках line-height = max от всех size).
struct StyledLine {
    std::vector<StyledChar> chars;
    float                   maxFontSize = 0.0f;
};

// Распарсить text в массив строк со стилями.
//
// Поддерживаемые теги (LIFO-стек на color/size; b/i - счётчик глубины):
//   <color=#RGB> / <color=#RRGGBB> / <color=#RRGGBBAA>     </color>
//   <size=N>     <size=+N>         <size=-N>                </size>
//   <b> / </b>           per-vertex SDF-weight (TMP-style)
//   <i> / </i>           CPU-shear top vertices
//   <br>                 перевод строки
//
// richText=false → парсинг тегов выключен, теги попадают в текст дословно
// (только '\n' остаётся разделителем строк).
FIRE2D_EXPORT void ParseStyledText(std::string_view text,
                                    Color defaultColor, float defaultSize,
                                    bool richText,
                                    std::vector<StyledLine>& outLines);

} // namespace Fire2D::UI
