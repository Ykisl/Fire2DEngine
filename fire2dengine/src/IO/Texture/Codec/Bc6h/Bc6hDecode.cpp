#include "Fire2D/IO/Texture/Codec/Bc6h.h"

#include "Bc6hMode11.h"
#include "../Bptc/BptcBits.h"
#include "../Bptc/BptcTables.h"

#include <cstring>

namespace Fire2D::IO::Bc6h {

using namespace detail;

void DecodeBlock(const uint8_t block[kBlockBytes], uint16_t halfs[48]) {
    Bptc::BitReader in(block);
    if (in.Read(5) != kMode11) {
        std::memset(halfs, 0, 48 * sizeof(uint16_t));
        return;
    }
    int un[2][3];
    for (int end = 0; end < 2; ++end)
        for (int c = 0; c < 3; ++c) un[end][c] = Unquantize(int(in.Read(kBits)));
    for (int i = 0; i < 16; ++i) {
        const int k = int(in.Read(i == 0 ? 3 : 4));
        for (int c = 0; c < 3; ++c)
            halfs[i * 3 + c] = Finish(Bptc::Interpolate(un[0][c], un[1][c], Bptc::kWeights4[k]));
    }
}

} // namespace Fire2D::IO::Bc6h
