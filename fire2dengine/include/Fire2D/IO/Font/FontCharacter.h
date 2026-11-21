#pragma once

#include "Fire2D/Graphics/Text/FontGlyph.h"

#include <cstdint>

namespace Fire2D::IO {

// Символ шрифта: кодовая точка + её глиф (UV в текстуре страницы, метрики в
// пикселях при baseSize). Глиф без пикселей (пробел) - w = h = 0.
struct FontCharacter {
    uint32_t            codepoint = 0;
    Graphics::FontGlyph glyph{};
};

} // namespace Fire2D::IO
