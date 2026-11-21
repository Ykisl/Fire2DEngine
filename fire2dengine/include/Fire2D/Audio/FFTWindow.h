#pragma once

#include <cstdint>

namespace Fire2D {

// Оконная функция спектра (Unity FFTWindow): гасит края выборки - меньше
// "размазывания" частоты по соседним полосам (Blackman/BlackmanHarris - чище
// всего, Rectangular - острее пик, но больше утечки).
enum class FFTWindow : uint8_t {
    Rectangular,
    Triangle,
    Hamming,
    Hanning,
    Blackman,
    BlackmanHarris,
};

} // namespace Fire2D
