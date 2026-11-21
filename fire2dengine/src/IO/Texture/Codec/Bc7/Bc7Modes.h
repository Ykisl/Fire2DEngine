#pragma once

#include <cstdint>

// Режимы блока BC7 (спецификация BPTC): поля и их ширина в битах.

namespace Fire2D::IO::Bc7 {

struct ModeInfo {
    int subsets;        // областей (1..3)
    int partitionBits;  // номер разбиения
    int rotationBits;   // поворот альфы (режимы 4, 5)
    int indexSelBits;   // выбор набора индексов (режим 4)
    int colorBits;      // бит на канал цвета конца (без p-бита)
    int alphaBits;      // бит альфы конца (0 - альфы нет, 255)
    int endpointPBits;  // p-бит на каждый конец
    int sharedPBits;    // p-бит на область (общий для двух концов)
    int indexBits;      // основной набор индексов
    int index2Bits;     // второй набор (режимы 4, 5), 0 - нет
};

inline constexpr ModeInfo kModes[8] = {
    { 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 },
    { 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 },
    { 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 },
    { 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 },
    { 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 },
    { 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 },
    { 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 },
    { 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 },
};

// Расширение n-битного значения до 8 бит повтором старших бит (n >= 4).
inline int Expand(int v, int bits) {
    v <<= 8 - bits;
    return v | (v >> bits);
}

} // namespace Fire2D::IO::Bc7
