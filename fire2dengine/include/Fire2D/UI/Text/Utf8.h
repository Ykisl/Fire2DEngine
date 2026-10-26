#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Fire2D::UI {

// Декодирует один UTF-8 codepoint из s начиная с позиции i. Сдвигает i на
// длину прочитанной последовательности. Невалидную/обрезанную подменяет '?'.
//
// Возвращает 0 если i достигла конца.
inline uint32_t DecodeUtf8Char(std::string_view s, std::size_t& i) {
    if (i >= s.size()) return 0;
    const std::uint8_t b0 = (std::uint8_t)s[i];
    if (b0 < 0x80) { ++i; return b0; }

    auto tail = [&](std::size_t n, std::uint32_t base) -> std::uint32_t {
        if (i + n >= s.size()) { i = s.size(); return '?'; }
        std::uint32_t cp = base;
        for (std::size_t k = 1; k <= n; ++k) {
            const std::uint8_t bk = (std::uint8_t)s[i + k];
            if ((bk & 0xC0) != 0x80) { i += k; return '?'; }
            cp = (cp << 6) | (bk & 0x3F);
        }
        i += n + 1;
        return cp;
    };

    if ((b0 & 0xE0) == 0xC0) return tail(1, b0 & 0x1F);
    if ((b0 & 0xF0) == 0xE0) return tail(2, b0 & 0x0F);
    if ((b0 & 0xF8) == 0xF0) return tail(3, b0 & 0x07);
    ++i;
    return '?';
}

} // namespace Fire2D::UI
