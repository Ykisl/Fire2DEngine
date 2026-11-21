#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Текстура pass'а: имя sampler'а и его слот (регистр tN / sN; GL - текстурный юнит).
struct ShaderSamplerBinding {
    std::string name;
    uint32_t    unit = 0;
};

} // namespace Fire2D::IO
