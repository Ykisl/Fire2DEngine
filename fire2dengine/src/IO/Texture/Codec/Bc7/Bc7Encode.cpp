#include "Fire2D/IO/Texture/Codec/Bc7.h"

#include "Bc7Fit.h"
#include "Bc7Modes.h"
#include "../Bptc/BptcBits.h"
#include "../Bptc/BptcTables.h"

#include <algorithm>
#include <cstring>
#include <numeric>
#include <utility>

namespace Fire2D::IO::Bc7 {

namespace {

constexpr int kRGB[3]  = { 0, 1, 2 };
constexpr int kRGBA[4] = { 0, 1, 2, 3 };
constexpr int kA[1]    = { 3 };

struct Search {
    int partitions2 = 2;    // лучших разбиений на 2 области (режимы 1, 3, 7)
    int partitions3 = 0;    // ... на 3 (режимы 0, 2)
    bool mode3 = false, modes02 = false, modes45 = true, mode4 = false, mode7 = false;
    int refine = 1;
};

Search SearchFor(Quality q) {
    Search s;
    switch (q) {
        case Quality::Fast:
            break;
        case Quality::Normal:
            s.partitions2 = 6; s.partitions3 = 3;
            s.mode3 = s.modes02 = s.mode4 = s.mode7 = true;
            s.refine = 2;
            break;
        case Quality::Slow:
            s.partitions2 = 16; s.partitions3 = 8;
            s.mode3 = s.modes02 = s.mode4 = s.mode7 = true;
            s.refine = 4;
            break;
    }
    return s;
}

// Концы, p-биты и индексы блока - для записи.
struct BlockData {
    int mode = 0, partition = 0, rotation = 0, indexSel = 0;
    int ep[6][4] = {};      // концы без p-бита: [область * 2 + конец][канал]
    int p[6] = {};
    int index1[16] = {}, index2[16] = {};
};

void Write(const BlockData& d, uint8_t out[kBlockBytes]) {
    const ModeInfo& m = kModes[d.mode];
    Bptc::BitWriter w;
    w.Write(1u << d.mode, d.mode + 1);
    w.Write(uint32_t(d.partition), m.partitionBits);
    w.Write(uint32_t(d.rotation), m.rotationBits);
    w.Write(uint32_t(d.indexSel), m.indexSelBits);
    const int ends = m.subsets * 2;
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < ends; ++i) w.Write(uint32_t(d.ep[i][c]), m.colorBits);
    if (m.alphaBits)
        for (int i = 0; i < ends; ++i) w.Write(uint32_t(d.ep[i][3]), m.alphaBits);
    if (m.endpointPBits)
        for (int i = 0; i < ends; ++i) w.Write(uint32_t(d.p[i]), 1);
    if (m.sharedPBits)
        for (int s = 0; s < m.subsets; ++s) w.Write(uint32_t(d.p[s * 2]), 1);
    for (int i = 0; i < 16; ++i) {
        const int s = Bptc::Subset(m.subsets, d.partition, i);
        const bool anchor = i == Bptc::Anchor(m.subsets, d.partition, s);
        w.Write(uint32_t(d.index1[i]), m.indexBits - (anchor ? 1 : 0));
    }
    if (m.index2Bits)
        for (int i = 0; i < 16; ++i) w.Write(uint32_t(d.index2[i]), m.index2Bits - (i == 0 ? 1 : 0));
    w.Store(out);
}

struct Encoder {
    int   px[16][4];
    float weights[4];
    int   refine = 1;
    float bestError = 1e30f;
    uint8_t best[kBlockBytes] = {};

    void Offer(float error, const BlockData& d) {
        if (error >= bestError) return;
        bestError = error;
        Write(d, best);
    }

    // Пиксели области s разбиения.
    static int List(int subsets, int partition, int s, int list[16]) {
        int n = 0;
        for (int i = 0; i < 16; ++i)
            if (Bptc::Subset(subsets, partition, i) == s) list[n++] = i;
        return n;
    }

    // Режимы с общими каналами (0-3, 6, 7): цвет и альфа (если есть) по одним индексам.
    // opaqueMode6 - непрозрачный блок режимом 6: подбирается только цвет, альфа
    // концов 127 с p-битом 1 (= 255 точно, а не 254 ради цвета).
    void Combined(int mode, int partition, bool opaqueMode6 = false) {
        const ModeInfo& m = kModes[mode];
        BlockData d;
        d.mode = mode;
        d.partition = partition;
        float error = 0.0f;
        for (int s = 0; s < m.subsets; ++s) {
            int list[16];
            const int n = List(m.subsets, partition, s, list);
            FitRequest r;
            r.pixels = px;
            r.list = list;
            r.count = n;
            const bool alpha = m.alphaBits && !opaqueMode6;
            r.channels = alpha ? kRGBA : kRGB;
            r.channelCount = alpha ? 4 : 3;
            r.channelBits[0] = r.channelBits[1] = r.channelBits[2] = m.colorBits;
            r.channelBits[3] = m.alphaBits;
            r.pbits = opaqueMode6       ? PBitMode::One
                    : m.endpointPBits   ? PBitMode::PerEndpoint
                    : m.sharedPBits     ? PBitMode::Shared : PBitMode::None;
            r.indexBits = m.indexBits;
            r.weights = weights;
            r.refineIterations = refine;
            FitResult f = FitSubset(r);
            const int anchor = Bptc::Anchor(m.subsets, partition, s);
            if (f.index[anchor] >> (m.indexBits - 1)) SwapEnds(f, list, n, m.indexBits);
            error += f.error;
            if (error >= bestError) return;
            for (int e = 0; e < 2; ++e) {
                for (int c = 0; c < 4; ++c) d.ep[s * 2 + e][c] = f.q[e][c];
                if (opaqueMode6) d.ep[s * 2 + e][3] = (1 << m.alphaBits) - 1;
                d.p[s * 2 + e] = f.p[e];
            }
            for (int i = 0; i < n; ++i) d.index1[list[i]] = f.index[list[i]];
        }
        Offer(error, d);
    }

    // Режимы 4 и 5: цвет и "альфа" (канал после поворота) - своими индексами.
    void Separate(int mode, int rotation, int indexSel) {
        const ModeInfo& m = kModes[mode];
        int rot[16][4];
        std::memcpy(rot, px, sizeof(rot));
        float w[4] = { weights[0], weights[1], weights[2], weights[3] };
        if (rotation) {
            for (auto& p : rot) std::swap(p[3], p[rotation - 1]);
            std::swap(w[3], w[rotation - 1]);
        }
        const int colorIndexBits = indexSel ? m.index2Bits : m.indexBits;
        const int alphaIndexBits = indexSel ? m.indexBits : m.index2Bits;
        int all[16];
        std::iota(all, all + 16, 0);

        FitRequest rc;
        rc.pixels = rot; rc.list = all; rc.count = 16;
        rc.channels = kRGB; rc.channelCount = 3;
        rc.channelBits[0] = rc.channelBits[1] = rc.channelBits[2] = m.colorBits;
        rc.indexBits = colorIndexBits; rc.weights = w; rc.refineIterations = refine;
        FitResult color = FitSubset(rc);
        if (color.error >= bestError) return;

        FitRequest ra = rc;
        ra.channels = kA; ra.channelCount = 1;
        ra.channelBits[3] = m.alphaBits;
        ra.indexBits = alphaIndexBits;
        FitResult alpha = FitSubset(ra);
        const float error = color.error + alpha.error;
        if (error >= bestError) return;

        if (color.index[0] >> (colorIndexBits - 1)) SwapEnds(color, all, 16, colorIndexBits);
        if (alpha.index[0] >> (alphaIndexBits - 1)) SwapEnds(alpha, all, 16, alphaIndexBits);
        BlockData d;
        d.mode = mode;
        d.rotation = rotation;
        d.indexSel = indexSel;
        for (int e = 0; e < 2; ++e) {
            for (int c = 0; c < 3; ++c) d.ep[e][c] = color.q[e][c];
            d.ep[e][3] = alpha.q[e][3];
        }
        for (int i = 0; i < 16; ++i) {
            d.index1[i] = indexSel ? alpha.index[i] : color.index[i];
            d.index2[i] = indexSel ? color.index[i] : alpha.index[i];
        }
        Offer(error, d);
    }

    // Лучшие разбиения по оценке (ошибка вне главной оси областей).
    void BestPartitions(int subsets, int count, bool withAlpha, int keep, int out[64]) {
        float score[64];
        for (int p = 0; p < count; ++p) {
            score[p] = 0.0f;
            for (int s = 0; s < subsets; ++s) {
                int list[16];
                const int n = List(subsets, p, s, list);
                score[p] += ResidualError(px, list, n, withAlpha ? kRGBA : kRGB, withAlpha ? 4 : 3, weights);
            }
        }
        std::iota(out, out + count, 0);
        std::partial_sort(out, out + std::min(keep, count), out + count,
                          [&](int a, int b) { return score[a] < score[b]; });
    }
};

} // namespace

void EncodeBlock(const uint8_t pixels[64], uint8_t block[kBlockBytes], const EncodeOptions& options) {
    Encoder enc;
    bool opaque = true;
    for (int i = 0; i < 16; ++i) {
        for (int c = 0; c < 4; ++c) enc.px[i][c] = pixels[i * 4 + c];
        opaque = opaque && pixels[i * 4 + 3] == 255;
    }
    enc.weights[0] = enc.weights[1] = enc.weights[2] = 1.0f;
    enc.weights[3] = options.alphaWeight;
    const Search s = SearchFor(options.quality);
    enc.refine = s.refine;

    enc.Combined(6, 0, opaque);
    int order[64];
    if (opaque) {
        enc.BestPartitions(2, 64, false, s.partitions2, order);
        for (int i = 0; i < s.partitions2; ++i) {
            enc.Combined(1, order[i]);
            if (s.mode3) enc.Combined(3, order[i]);
        }
        if (s.modes02 && s.partitions3 > 0) {
            enc.BestPartitions(3, 16, false, s.partitions3, order);
            for (int i = 0; i < s.partitions3; ++i) enc.Combined(0, order[i]);
            enc.BestPartitions(3, 64, false, s.partitions3, order);
            for (int i = 0; i < s.partitions3; ++i) enc.Combined(2, order[i]);
        }
    } else {
        for (int rot = 0; rot < 4; ++rot) {
            enc.Separate(5, rot, 0);
            if (s.mode4) {
                enc.Separate(4, rot, 0);
                enc.Separate(4, rot, 1);
            }
        }
        if (s.mode7) {
            enc.BestPartitions(2, 64, true, s.partitions2, order);
            for (int i = 0; i < s.partitions2; ++i) enc.Combined(7, order[i]);
        }
    }
    std::memcpy(block, enc.best, kBlockBytes);
}

} // namespace Fire2D::IO::Bc7
