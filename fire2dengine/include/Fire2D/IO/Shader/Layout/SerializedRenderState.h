#pragma once

#include <cstdint>

// Коды фиксированных стадий в .fgs (u8). Повторяют RHI-перечисления, но
// записаны явно: изменение RHI-enum'а не сдвигает значения старых файлов.
// Перевод в RHI и обратно - в ShaderSerialization.cpp.

namespace Fire2D::IO {

enum class SerializedBlendFactor : uint8_t {
    Zero = 0, One = 1,
    SrcAlpha = 2, OneMinusSrcAlpha = 3,
    DstAlpha = 4, OneMinusDstAlpha = 5,
    SrcColor = 6, OneMinusSrcColor = 7,
    DstColor = 8, OneMinusDstColor = 9,
};
enum class SerializedBlendOp : uint8_t {
    Add = 0, Subtract = 1, ReverseSubtract = 2, Min = 3, Max = 4,
};
enum class SerializedCullMode : uint8_t {
    Off = 0, Front = 1, Back = 2,
};
enum class SerializedCompareOp : uint8_t {
    Never = 0, Less = 1, LessEqual = 2, Equal = 3,
    NotEqual = 4, GreaterEqual = 5, Greater = 6, Always = 7,
};
enum class SerializedStencilOp : uint8_t {
    Keep = 0, Zero = 1, Replace = 2,
    IncrementClamp = 3, DecrementClamp = 4, Invert = 5,
    IncrementWrap = 6, DecrementWrap = 7,
};

} // namespace Fire2D::IO
