#include "Fire2D/IO/Texture/Codec/Bc6h.h"

#include "Bc6hMode11.h"
#include "../Bptc/BptcBits.h"
#include "../Bptc/BptcTables.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Fire2D::IO::Bc6h {

using namespace detail;

namespace {

// Шкала интерполяции, в которой цель - half h: (u * 31) >> 6 ~ h.
float ToScale(uint16_t h) { return float(h) * 64.0f / 31.0f; }

int Quantize(float u) {
    int best = 0;
    float bestErr = 1e30f;
    const int q0 = int(std::floor((u - 32.0f) / 64.0f));
    for (int q = std::max(0, q0 - 1); q <= std::min(kMaxQ, q0 + 2); ++q) {
        const float err = std::fabs(float(Unquantize(q)) - u);
        if (err < bestErr) { bestErr = err; best = q; }
    }
    return best;
}

struct Fit {
    int   q[2][3] = {};
    int   index[16] = {};
    float error = 1e30f;
};

// Индексы по ближайшему значению палитры; ошибка - в битах half (почти
// логарифмическая шкала: относительная ошибка яркости).
Fit Evaluate(const uint16_t target[16][3], const float e[2][3]) {
    Fit f;
    int un[2][3];
    for (int end = 0; end < 2; ++end)
        for (int c = 0; c < 3; ++c) {
            f.q[end][c] = Quantize(e[end][c]);
            un[end][c]  = Unquantize(f.q[end][c]);
        }
    int pal[16][3];
    for (int k = 0; k < 16; ++k)
        for (int c = 0; c < 3; ++c)
            pal[k][c] = Finish(Bptc::Interpolate(un[0][c], un[1][c], Bptc::kWeights4[k]));
    f.error = 0.0f;
    for (int i = 0; i < 16; ++i) {
        float best = 1e30f;
        for (int k = 0; k < 16; ++k) {
            float err = 0.0f;
            for (int c = 0; c < 3; ++c) {
                const float d = float(int(target[i][c]) - pal[k][c]);
                err += d * d;
            }
            if (err < best) { best = err; f.index[i] = k; }
        }
        f.error += best;
    }
    return f;
}

bool Refit(const float u[16][3], const int index[16], float e[2][3]) {
    float a = 0.0f, b = 0.0f, c = 0.0f, r0[3] = {}, r1[3] = {};
    for (int i = 0; i < 16; ++i) {
        const float t = float(Bptc::kWeights4[index[i]]) / 64.0f, s = 1.0f - t;
        a += s * s; b += s * t; c += t * t;
        for (int k = 0; k < 3; ++k) { r0[k] += s * u[i][k]; r1[k] += t * u[i][k]; }
    }
    const float det = a * c - b * b;
    if (std::fabs(det) < 1e-6f) return false;
    for (int k = 0; k < 3; ++k) {
        e[0][k] = std::clamp((c * r0[k] - b * r1[k]) / det, 0.0f, 65535.0f);
        e[1][k] = std::clamp((a * r1[k] - b * r0[k]) / det, 0.0f, 65535.0f);
    }
    return true;
}

} // namespace

void EncodeBlock(const float rgb[48], uint8_t block[kBlockBytes]) {
    uint16_t target[16][3];
    float    u[16][3];
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 3; ++c) {
            const float v = std::max(0.0f, rgb[i * 3 + c]);
            target[i][c] = FloatToHalf(v == v ? v : 0.0f);
            u[i][c]      = ToScale(target[i][c]);
        }
    // Главная ось в шкале интерполяции (биты half - почти логарифм яркости).
    float mean[3] = {};
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 3; ++c) mean[c] += u[i][c] / 16.0f;
    float cov[3][3] = {};
    for (int i = 0; i < 16; ++i)
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) cov[a][b] += (u[i][a] - mean[a]) * (u[i][b] - mean[b]);
    int start = 0;
    for (int c = 1; c < 3; ++c) if (cov[c][c] > cov[start][start]) start = c;
    float v[3] = { cov[0][start], cov[1][start], cov[2][start] };
    for (int it = 0; it < 8; ++it) {
        float nv[3] = {}, len = 0.0f;
        for (int a = 0; a < 3; ++a) {
            for (int b = 0; b < 3; ++b) nv[a] += cov[a][b] * v[b];
            len += nv[a] * nv[a];
        }
        if (len < 1e-12f) { v[0] = v[1] = v[2] = 0.0f; break; }
        len = std::sqrt(len);
        for (int a = 0; a < 3; ++a) v[a] = nv[a] / len;
    }
    float tMin = 1e30f, tMax = -1e30f;
    for (int i = 0; i < 16; ++i) {
        float t = 0.0f;
        for (int c = 0; c < 3; ++c) t += (u[i][c] - mean[c]) * v[c];
        tMin = std::min(tMin, t);
        tMax = std::max(tMax, t);
    }
    float e[2][3];
    for (int c = 0; c < 3; ++c) {
        e[0][c] = std::clamp(mean[c] + v[c] * tMin, 0.0f, 65535.0f);
        e[1][c] = std::clamp(mean[c] + v[c] * tMax, 0.0f, 65535.0f);
    }
    Fit best = Evaluate(target, e);
    for (int it = 0; it < 3 && best.error > 0.0f; ++it) {
        if (!Refit(u, best.index, e)) break;
        Fit next = Evaluate(target, e);
        if (next.error >= best.error) break;
        best = next;
    }
    // Якорь (пиксель 0): старший бит индекса - ноль.
    if (best.index[0] >= 8) {
        std::swap(best.q[0], best.q[1]);
        for (int& k : best.index) k = 15 - k;
    }
    Bptc::BitWriter w;
    w.Write(kMode11, 5);
    for (int end = 0; end < 2; ++end)
        for (int c = 0; c < 3; ++c) w.Write(uint32_t(best.q[end][c]), kBits);
    for (int i = 0; i < 16; ++i) w.Write(uint32_t(best.index[i]), i == 0 ? 3 : 4);
    w.Store(block);
}

} // namespace Fire2D::IO::Bc6h
