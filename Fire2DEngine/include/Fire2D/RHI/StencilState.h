#pragma once

#include <cstdint>
#include "Fire2D/RHI/CompareOp.h"

namespace Fire2D::RHI {

enum class StencilOp : uint8_t {
    Keep,            // не менять
    Zero,            // обнулить
    Replace,         // заменить на reference
    IncrementClamp,  // +1 с насыщением
    DecrementClamp,  // -1 с насыщением
    Invert,          // побитовая инверсия
    IncrementWrap,   // +1 с переполнением
    DecrementWrap,   // -1 с переполнением
};

// Действия, выполняемые по результатам теста для одной стороны грани.
// На практике 2D-движок использует одни и те же операции для front и back
// (см. StencilState::front/back ниже — оба инициализированы одинаково).
struct StencilFaceOps {
    CompareOp compare     = CompareOp::Always;
    StencilOp failOp      = StencilOp::Keep;  // stencil test failed
    StencilOp depthFailOp = StencilOp::Keep;  // stencil passed, depth failed
    StencilOp passOp      = StencilOp::Keep;  // оба прошли
};

// По умолчанию stencil выключен. Типичный 2D-юзкейс — UI-маски (как
// Unity RectMask2D): один pass пишет ref в stencil, остальные пассы
// рисуют только там, где stencil == ref.
struct StencilState {
    bool           enabled   = false;
    uint8_t        readMask  = 0xFF;
    uint8_t        writeMask = 0xFF;
    uint8_t        reference = 0;
    StencilFaceOps front;
    StencilFaceOps back;       // совпадает с front по дефолту
};

} // namespace Fire2D::RHI
