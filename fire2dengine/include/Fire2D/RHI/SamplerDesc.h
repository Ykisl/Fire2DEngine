#pragma once

#include "Fire2D/RHI/TextureTypes.h"

namespace Fire2D::RHI {

// Сэмплер, не привязанный к текстуре: SamplerState шейдера трассировки
// (у растровых шейдеров сэмплер берётся из опций текстуры).
struct SamplerDesc {
    TextureFilter minFilter = TextureFilter::Linear;
    TextureFilter magFilter = TextureFilter::Linear;
    bool          mipmaps   = true;    // трилинейная выборка между мипами
    TextureWrap   wrapU     = TextureWrap::Repeat;
    TextureWrap   wrapV     = TextureWrap::Repeat;
};

} // namespace Fire2D::RHI
