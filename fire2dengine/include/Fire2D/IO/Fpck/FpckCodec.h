#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Codec для FpckEntry data blob. Raw = без сжатия (например уже сжатый
// PNG/OGG - повторная компрессия не выигрывает). Lz4 = стандартный блок LZ4
// (IO::Compression::Lz4: CompressBlock(Max) при упаковке, DecompressBlock в рантайме).
// zstd/deflate можно добавить позже без break compat - это просто новые
// значения enum, старые .fpck продолжат читаться.
enum class FpckCodec : uint16_t {
    Raw = 0,
    Lz4 = 1,
};

} // namespace Fire2D::IO
