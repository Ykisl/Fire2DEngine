#pragma once

#include "Fire2D/RHI/TextureTypes.h"

#include <cstdint>
#include <vector>

namespace Fire2D::RHI::D3D12 {

// Мип-цепочка на CPU (в D3D12 нет glGenerateMipmap): уровень 0 - копия, дальше
// фильтр 2x2. Пиксели - в формате ресурса (RGB8 уже расширен до RGBA8); sRGB
// усредняется в линейном пространстве, как glGenerateMipmap. Форматы без
// поддержки (float, depth) - только уровень 0.
std::vector<std::vector<uint8_t>> BuildMipChain(PixelFormat format, std::vector<uint8_t> level0,
                                                uint32_t width, uint32_t height);

} // namespace Fire2D::RHI::D3D12
