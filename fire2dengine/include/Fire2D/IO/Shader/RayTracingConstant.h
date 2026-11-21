#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Поле cbuffer'а space0 шейдера трассировки (глобальные переменные - в $Globals).
struct RayTracingConstant {
    // Значения записаны в файле.
    enum class BaseType : uint8_t { Float = 0, Int = 1, UInt = 2, Bool = 3 };

    std::string name;
    uint32_t    buffer   = 0;   // регистр b cbuffer'а
    uint32_t    offset   = 0;   // байт от начала cbuffer'а
    uint32_t    size     = 0;
    BaseType    baseType = BaseType::Float;
    uint8_t     rows     = 1;   // 1 - скаляр/вектор; матрица - строк
    uint8_t     columns  = 1;
    uint32_t    elements = 0;   // массив: число элементов, 0 - не массив
    bool        rowMajor = false;
};

} // namespace Fire2D::IO
