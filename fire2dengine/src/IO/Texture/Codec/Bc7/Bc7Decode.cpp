#include "Fire2D/IO/Texture/Codec/Bc7.h"

#include "Bc7Modes.h"
#include "../Bptc/BptcBits.h"
#include "../Bptc/BptcTables.h"

#include <cstring>
#include <utility>

namespace Fire2D::IO::Bc7 {

void DecodeBlock(const uint8_t block[kBlockBytes], uint8_t pixels[64]) {
    int mode = 0;
    while (mode < 8 && ((block[0] >> mode) & 1) == 0) ++mode;
    if (mode == 8) {                                     // зарезервированный режим
        std::memset(pixels, 0, 64);
        return;
    }
    const ModeInfo& m = kModes[mode];
    Bptc::BitReader in(block);
    in.Read(mode + 1);
    const int partition = int(in.Read(m.partitionBits));
    const int rotation  = int(in.Read(m.rotationBits));
    const int indexSel  = int(in.Read(m.indexSelBits));

    const int ends = m.subsets * 2;
    int ep[6][4] = {};
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < ends; ++i) ep[i][c] = int(in.Read(m.colorBits));
    if (m.alphaBits)
        for (int i = 0; i < ends; ++i) ep[i][3] = int(in.Read(m.alphaBits));

    // p-биты: младший бит значения конца (у каждого конца или общий на область).
    int colorBits = m.colorBits, alphaBits = m.alphaBits;
    if (m.endpointPBits || m.sharedPBits) {
        int p[6] = {};
        if (m.endpointPBits) for (int i = 0; i < ends; ++i) p[i] = int(in.Read(1));
        else for (int s = 0; s < m.subsets; ++s) p[s * 2] = p[s * 2 + 1] = int(in.Read(1));
        for (int i = 0; i < ends; ++i) {
            for (int c = 0; c < 3; ++c) ep[i][c] = (ep[i][c] << 1) | p[i];
            if (m.alphaBits) ep[i][3] = (ep[i][3] << 1) | p[i];
        }
        ++colorBits;
        if (m.alphaBits) ++alphaBits;
    }
    for (int i = 0; i < ends; ++i) {
        for (int c = 0; c < 3; ++c) ep[i][c] = Expand(ep[i][c], colorBits);
        ep[i][3] = m.alphaBits ? Expand(ep[i][3], alphaBits) : 255;
    }

    // Индексы: у якорного пикселя каждой области - на бит короче.
    int index1[16], index2[16] = {};
    for (int i = 0; i < 16; ++i) {
        const int s = Bptc::Subset(m.subsets, partition, i);
        const bool anchor = i == Bptc::Anchor(m.subsets, partition, s);
        index1[i] = int(in.Read(m.indexBits - (anchor ? 1 : 0)));
    }
    if (m.index2Bits)
        for (int i = 0; i < 16; ++i) index2[i] = int(in.Read(m.index2Bits - (i == 0 ? 1 : 0)));

    for (int i = 0; i < 16; ++i) {
        const int s = Bptc::Subset(m.subsets, partition, i);
        const int* e0 = ep[s * 2];
        const int* e1 = ep[s * 2 + 1];
        int colorIndex = index1[i], alphaIndex = index1[i];
        int cBits = m.indexBits, aBits = m.indexBits;
        if (m.index2Bits) {
            if (indexSel) { colorIndex = index2[i]; cBits = m.index2Bits; }
            else          { alphaIndex = index2[i]; aBits = m.index2Bits; }
        }
        const int wc = Bptc::Weights(cBits)[colorIndex];
        const int wa = Bptc::Weights(aBits)[alphaIndex];
        int px[4] = {
            Bptc::Interpolate(e0[0], e1[0], wc),
            Bptc::Interpolate(e0[1], e1[1], wc),
            Bptc::Interpolate(e0[2], e1[2], wc),
            Bptc::Interpolate(e0[3], e1[3], wa),
        };
        if (rotation) std::swap(px[3], px[rotation - 1]);   // 1 - R, 2 - G, 3 - B
        for (int c = 0; c < 4; ++c) pixels[i * 4 + c] = uint8_t(px[c]);
    }
}

} // namespace Fire2D::IO::Bc7
