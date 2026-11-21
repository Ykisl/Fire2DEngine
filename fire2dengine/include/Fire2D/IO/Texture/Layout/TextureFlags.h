#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Биты TextureHeader::flags запечённой текстуры (поля TextureData).
//
// SRgb         - цвет в sRGB (TextureData::srgb).
// PremulAlpha  - RGB умножен на альфу (TextureData::premultiplied).
// RowsBottomUp - строки снизу вверх: только блочно-сжатые уровни, запечённые под
//                бэкенд с началом снизу (TextureData::rowsBottomUp).
// Биты 3-4     - запечённый фильтр (TextureFilterChoice.h).
enum class TextureFlags : uint16_t {
    None         = 0,
    SRgb         = 1u << 0,
    PremulAlpha  = 1u << 1,
    RowsBottomUp = 1u << 2,
};

} // namespace Fire2D::IO
