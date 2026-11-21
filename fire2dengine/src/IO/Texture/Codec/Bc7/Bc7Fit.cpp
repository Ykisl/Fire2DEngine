#include "Bc7Fit.h"

#include "Bc7Modes.h"
#include "../Bptc/BptcTables.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Fire2D::IO::Bc7 {

namespace {

// Среднее, главная ось (единичная, в пространстве каналов) и дисперсия вдоль
// неё / полная - по пикселям области. Ковариация взвешена по каналам.
void Analyze(const int (*px)[4], const int* list, int n, const int* ch, int nch,
             const float* weights, float mean[4], float axis[4], float& lambda, float& total) {
    float sw[4];
    for (int c = 0; c < nch; ++c) {
        sw[c] = std::sqrt(weights[ch[c]]);
        float s = 0.0f;
        for (int i = 0; i < n; ++i) s += float(px[list[i]][ch[c]]);
        mean[c] = s / float(n);
    }
    float cov[4][4] = {};
    for (int i = 0; i < n; ++i) {
        float d[4];
        for (int c = 0; c < nch; ++c) d[c] = (float(px[list[i]][ch[c]]) - mean[c]) * sw[c];
        for (int a = 0; a < nch; ++a)
            for (int b = a; b < nch; ++b) cov[a][b] += d[a] * d[b];
    }
    for (int a = 0; a < nch; ++a)
        for (int b = 0; b < a; ++b) cov[a][b] = cov[b][a];
    total = 0.0f;
    int start = 0;
    for (int c = 0; c < nch; ++c) {
        total += cov[c][c];
        if (cov[c][c] > cov[start][start]) start = c;
    }
    // Степенной метод от столбца с наибольшей дисперсией.
    float v[4] = {};
    for (int c = 0; c < nch; ++c) v[c] = cov[c][start];
    lambda = 0.0f;
    for (int it = 0; it < 8; ++it) {
        float nv[4] = {}, len = 0.0f;
        for (int a = 0; a < nch; ++a) {
            for (int b = 0; b < nch; ++b) nv[a] += cov[a][b] * v[b];
            len += nv[a] * nv[a];
        }
        if (len < 1e-12f) { for (int c = 0; c < nch; ++c) v[c] = 0.0f; break; }
        len = std::sqrt(len);
        for (int c = 0; c < nch; ++c) v[c] = nv[c] / len;
    }
    for (int a = 0; a < nch; ++a)
        for (int b = 0; b < nch; ++b) lambda += v[a] * cov[a][b] * v[b];
    // Ось в исходном пространстве (снять веса) и нормировать.
    float len = 0.0f;
    for (int c = 0; c < nch; ++c) {
        axis[c] = sw[c] > 0.0f ? v[c] / sw[c] : 0.0f;
        len += axis[c] * axis[c];
    }
    len = std::sqrt(len);
    for (int c = 0; c < nch; ++c) axis[c] = len > 1e-12f ? axis[c] / len : 0.0f;
}

int ExpandValue(int q, int bits, int p) {
    return p >= 0 ? Expand((q << 1) | p, bits + 1) : Expand(q, bits);
}

// Ближайшее представимое значение канала: q из bits бит (+ p-бит).
int QuantizeValue(float x, int bits, int p, int& expanded) {
    const int   n      = p >= 0 ? bits + 1 : bits;
    const int   maxQ   = (1 << bits) - 1;
    const float scaled = x * float((1 << n) - 1) / 255.0f;
    const int   q0     = p >= 0 ? int(std::floor((scaled - float(p)) * 0.5f + 0.5f))
                                : int(std::floor(scaled + 0.5f));
    int bestQ = 0, bestE = 0;
    float bestErr = 1e30f;
    for (int q = std::max(0, q0 - 1); q <= std::min(maxQ, q0 + 1); ++q) {
        const int e = ExpandValue(q, bits, p);
        const float err = std::fabs(float(e) - x);
        if (err < bestErr) { bestErr = err; bestQ = q; bestE = e; }
    }
    expanded = bestE;
    return bestQ;
}

// Квантование концов под режим; E - концы в 8 битах (для палитры).
void QuantizeEnds(const FitRequest& r, const float e[2][4], FitResult& f, int E[2][4]) {
    auto endError = [&](int end, int p, int q[4], int ex[4]) {
        float err = 0.0f;
        for (int c = 0; c < r.channelCount; ++c) {
            const int ch = r.channels[c];
            q[ch] = QuantizeValue(e[end][c], r.channelBits[ch], p, ex[ch]);
            const float d = float(ex[ch]) - e[end][c];
            err += d * d * r.weights[ch];
        }
        return err;
    };
    int q[2][2][4] = {}, ex[2][2][4] = {};   // [p][end][ch]
    if (r.pbits == PBitMode::None) {
        for (int end = 0; end < 2; ++end) {
            endError(end, -1, f.q[end], E[end]);
            f.p[end] = 0;
        }
        return;
    }
    if (r.pbits == PBitMode::One) {
        for (int end = 0; end < 2; ++end) {
            endError(end, 1, f.q[end], E[end]);
            f.p[end] = 1;
        }
        return;
    }
    float err[2][2];
    for (int p = 0; p < 2; ++p)
        for (int end = 0; end < 2; ++end) err[p][end] = endError(end, p, q[p][end], ex[p][end]);
    int pick[2];
    if (r.pbits == PBitMode::PerEndpoint) {
        pick[0] = err[1][0] < err[0][0] ? 1 : 0;
        pick[1] = err[1][1] < err[0][1] ? 1 : 0;
    } else {
        pick[0] = pick[1] = err[1][0] + err[1][1] < err[0][0] + err[0][1] ? 1 : 0;
    }
    for (int end = 0; end < 2; ++end) {
        f.p[end] = pick[end];
        for (int c = 0; c < r.channelCount; ++c) {
            const int ch = r.channels[c];
            f.q[end][ch] = q[pick[end]][end][ch];
            E[end][ch]   = ex[pick[end]][end][ch];
        }
    }
}

// Индексы по ближайшему цвету палитры; возвращает ошибку области.
float Assign(const FitRequest& r, const int E[2][4], int index[16]) {
    const int      levels = 1 << r.indexBits;
    const uint8_t* w      = Bptc::Weights(r.indexBits);
    int pal[16][4];
    for (int k = 0; k < levels; ++k)
        for (int c = 0; c < r.channelCount; ++c) {
            const int ch = r.channels[c];
            pal[k][ch] = Bptc::Interpolate(E[0][ch], E[1][ch], w[k]);
        }
    float total = 0.0f;
    for (int i = 0; i < r.count; ++i) {
        const int* x = r.pixels[r.list[i]];
        float best = 1e30f;
        int bestK = 0;
        for (int k = 0; k < levels; ++k) {
            float err = 0.0f;
            for (int c = 0; c < r.channelCount; ++c) {
                const int ch = r.channels[c];
                const float d = float(x[ch] - pal[k][ch]);
                err += d * d * r.weights[ch];
            }
            if (err < best) { best = err; bestK = k; }
        }
        index[r.list[i]] = bestK;
        total += best;
    }
    return total;
}

FitResult Evaluate(const FitRequest& r, const float e[2][4]) {
    FitResult f;
    int E[2][4] = {};
    QuantizeEnds(r, e, f, E);
    f.error = Assign(r, E, f.index);
    return f;
}

// Концы по наименьшим квадратам при заданных индексах.
bool Refit(const FitRequest& r, const int index[16], float e[2][4]) {
    const uint8_t* w = Bptc::Weights(r.indexBits);
    float a = 0.0f, b = 0.0f, c = 0.0f, r0[4] = {}, r1[4] = {};
    for (int i = 0; i < r.count; ++i) {
        const int*  x = r.pixels[r.list[i]];
        const float t = float(w[index[r.list[i]]]) / 64.0f;
        const float s = 1.0f - t;
        a += s * s; b += s * t; c += t * t;
        for (int k = 0; k < r.channelCount; ++k) {
            r0[k] += s * float(x[r.channels[k]]);
            r1[k] += t * float(x[r.channels[k]]);
        }
    }
    const float det = a * c - b * b;
    if (std::fabs(det) < 1e-6f) return false;
    for (int k = 0; k < r.channelCount; ++k) {
        e[0][k] = std::clamp((c * r0[k] - b * r1[k]) / det, 0.0f, 255.0f);
        e[1][k] = std::clamp((a * r1[k] - b * r0[k]) / det, 0.0f, 255.0f);
    }
    return true;
}

} // namespace

FitResult FitSubset(const FitRequest& r) {
    FitResult best;
    if (r.count == 0) { best.error = 0.0f; return best; }
    float mean[4], axis[4], lambda, total;
    Analyze(r.pixels, r.list, r.count, r.channels, r.channelCount, r.weights, mean, axis, lambda, total);
    float tMin = 1e30f, tMax = -1e30f;
    for (int i = 0; i < r.count; ++i) {
        float t = 0.0f;
        for (int c = 0; c < r.channelCount; ++c)
            t += (float(r.pixels[r.list[i]][r.channels[c]]) - mean[c]) * axis[c];
        tMin = std::min(tMin, t);
        tMax = std::max(tMax, t);
    }
    float e[2][4];
    for (int c = 0; c < r.channelCount; ++c) {
        e[0][c] = std::clamp(mean[c] + axis[c] * tMin, 0.0f, 255.0f);
        e[1][c] = std::clamp(mean[c] + axis[c] * tMax, 0.0f, 255.0f);
    }
    best = Evaluate(r, e);
    for (int it = 0; it < r.refineIterations && best.error > 0.0f; ++it) {
        if (!Refit(r, best.index, e)) break;
        FitResult next = Evaluate(r, e);
        if (next.error >= best.error) break;
        best = next;
    }
    return best;
}

float ResidualError(const int (*pixels)[4], const int* list, int count,
                    const int* channels, int channelCount, const float* weights) {
    if (count < 2) return 0.0f;
    float mean[4], axis[4], lambda, total;
    Analyze(pixels, list, count, channels, channelCount, weights, mean, axis, lambda, total);
    return std::max(0.0f, total - lambda);
}

void SwapEnds(FitResult& fit, const int* list, int count, int indexBits) {
    std::swap(fit.q[0], fit.q[1]);
    std::swap(fit.p[0], fit.p[1]);
    const int top = (1 << indexBits) - 1;
    for (int i = 0; i < count; ++i) fit.index[list[i]] = top - fit.index[list[i]];
}

} // namespace Fire2D::IO::Bc7
