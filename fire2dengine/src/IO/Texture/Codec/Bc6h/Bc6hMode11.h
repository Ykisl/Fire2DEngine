#pragma once

#include <cstdint>

// Режим 11 BC6H (одна область, концы по 10 бит без дельт, индексы по 4 бита) -
// общее кодировщика и распаковщика: раскладка и перевод концов в шкалу
// интерполяции и обратно в биты half (unsigned, UF16).

namespace Fire2D::IO::Bc6h::detail {

inline constexpr uint32_t kMode11 = 0x03;   // 5 бит режима
inline constexpr int      kBits   = 10;
inline constexpr int      kMaxQ   = (1 << kBits) - 1;

// Конец (10 бит) -> 16-битная шкала интерполяции (unsigned).
inline int Unquantize(int x) {
    if (x == 0) return 0;
    if (x == kMaxQ) return 0xFFFF;
    return ((x << 16) + 0x8000) >> kBits;
}

// Интерполированное значение -> биты half (unsigned).
inline uint16_t Finish(int v) { return uint16_t((v * 31) >> 6); }

} // namespace Fire2D::IO::Bc6h::detail
