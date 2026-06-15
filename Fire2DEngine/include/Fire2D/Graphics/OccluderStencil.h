#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/StencilState.h"

#include <cstdint>

namespace Fire2D::Graphics {

// Stencil-состояния для post-fx occluder mask (см. PostFxMask / docs).
//
// Идея: помеченные draw'ы (передний solid-террейн) пишут stencil-бит во время
// scene->RT прохода. Это FIXED-FUNCTION - метка едет на ЛЮБОМ шейдере и любом
// vertex-layout'е, поэтому работает и для SpriteRenderer'ов, и для кастом-мешей
// с собственными шейдерами без их модификации. После сцены маска резолвится в
// R8-текстуру stencil-TEST квадом (единственная stencil-операция, доступная
// post-side на GLES3/WebGL2 - сам stencil там не сэмплится).
//
// Бит 0 (0x01) зарезервирован под post-fx occlusion. write/read маски
// изолируют его - другие биты свободны под будущие нужды (напр. UI RectMask2D).

inline constexpr uint8_t kPostFxOccluderBit = 0x01;

// Write-состояние: помеченный draw пишет бит 0 = 1.
// compare=Always (метим всю покрытую площадь); passOp/depthFailOp=Replace -
// depthFailOp важен, чтобы 2D-окклюдер ЗА другим спрайтом по depth всё равно
// помечал покрытие (2D-покрытие позиционное, не depth-зависимое).
FIRE2D_EXPORT const RHI::StencilState& OccluderStencilWrite();

// Test-состояние для резолва: пройти там где бит 0 == 1, ничего не писать.
// compare=Equal, reference=1, readMask=0x01, writeMask=0.
FIRE2D_EXPORT const RHI::StencilState& OccluderStencilTest();

// Stencil выключен (для не-помеченных run'ов / сброса).
FIRE2D_EXPORT const RHI::StencilState& StencilDisabled();

} // namespace Fire2D::Graphics
