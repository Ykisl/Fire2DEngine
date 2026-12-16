#pragma once
#include "IconHeader.h"
#include "IconImageEntry.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Fire2D::IO::Icon {
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;   // top-down RGBA8
};

// Area-average resize, alpha-weighted (RGB усредняется по покрытию*alpha,
// alpha - по покрытию). Корректно для краёв иконки (нет тёмных ореолов).
inline Image Resize(const Image& s, int dw, int dh) {
    Image d; d.w = dw; d.h = dh; d.rgba.assign((size_t)dw * dh * 4, 0);
    if (s.w <= 0 || s.h <= 0) return d;
    for (int y = 0; y < dh; ++y) {
        const float sy0 = (float)y * s.h / dh, sy1 = (float)(y + 1) * s.h / dh;
        const int iy0 = std::max(0, (int)std::floor(sy0));
        const int iy1 = std::min(s.h, (int)std::ceil(sy1));
        for (int x = 0; x < dw; ++x) {
            const float sx0 = (float)x * s.w / dw, sx1 = (float)(x + 1) * s.w / dw;
            const int ix0 = std::max(0, (int)std::floor(sx0));
            const int ix1 = std::min(s.w, (int)std::ceil(sx1));
            double ar = 0, ag = 0, ab = 0, aa = 0, wsum = 0;
            for (int sy = iy0; sy < iy1; ++sy) {
                const float cy = std::min((float)sy + 1, sy1) - std::max((float)sy, sy0);
                if (cy <= 0) continue;
                for (int sx = ix0; sx < ix1; ++sx) {
                    const float cx = std::min((float)sx + 1, sx1) - std::max((float)sx, sx0);
                    if (cx <= 0) continue;
                    const double wgt = (double)cx * cy;
                    const uint8_t* p = &s.rgba[((size_t)sy * s.w + sx) * 4];
                    const double al = p[3] / 255.0;
                    ar += p[0] * al * wgt; ag += p[1] * al * wgt; ab += p[2] * al * wgt;
                    aa += al * wgt; wsum += wgt;
                }
            }
            uint8_t* o = &d.rgba[((size_t)y * dw + x) * 4];
            auto cl = [](double v) -> uint8_t { return (uint8_t)std::clamp(v + 0.5, 0.0, 255.0); };
            if (aa > 1e-9) { o[0] = cl(ar / aa); o[1] = cl(ag / aa); o[2] = cl(ab / aa); }
            o[3] = (wsum > 1e-9) ? cl(aa / wsum * 255.0) : 0;
        }
    }
    return d;
}

// Nearest-neighbour - для апскейла мелких/pixel-art иконок: пиксели остаются
// чёткими прямоугольниками, без интерполяционного мыла.
inline Image ResizeNearest(const Image& s, int dw, int dh) {
    Image d; d.w = dw; d.h = dh; d.rgba.assign((size_t)dw * dh * 4, 0);
    if (s.w <= 0 || s.h <= 0) return d;
    for (int y = 0; y < dh; ++y) {
        const int sy = std::min(s.h - 1, (int)(((double)y + 0.5) * s.h / dh));
        for (int x = 0; x < dw; ++x) {
            const int sx = std::min(s.w - 1, (int)(((double)x + 0.5) * s.w / dw));
            std::memcpy(&d.rgba[((size_t)y * dw + x) * 4],
                        &s.rgba[((size_t)sy * s.w + sx) * 4], 4);
        }
    }
    return d;
}

// Вписать source в target×target с СОХРАНЕНИЕМ АСПЕКТА и отцентрировать на
// прозрачном квадрате (letterbox/pillarbox прозрачностью). Фильтр выбирается
// по направлению: апскейл → nearest (чётко), даунскейл → area-average.
inline Image FitOnCanvas(const Image& src, int target) {
    Image canvas; canvas.w = target; canvas.h = target;
    canvas.rgba.assign((size_t)target * target * 4, 0);   // прозрачный фон
    if (src.w <= 0 || src.h <= 0) return canvas;

    const double scale = std::min((double)target / src.w, (double)target / src.h);
    const int fitW = std::clamp((int)std::lround(src.w * scale), 1, target);
    const int fitH = std::clamp((int)std::lround(src.h * scale), 1, target);

    const bool upscaling = (fitW >= src.w && fitH >= src.h);
    const Image fit = upscaling ? ResizeNearest(src, fitW, fitH)
                                : Resize(src, fitW, fitH);

    const int ox = (target - fitW) / 2;   // центрируем
    const int oy = (target - fitH) / 2;
    for (int y = 0; y < fitH; ++y) {
        std::memcpy(&canvas.rgba[((size_t)(oy + y) * target + ox) * 4],
                    &fit.rgba[((size_t)y * fitW) * 4],
                    (size_t)fitW * 4);
    }
    return canvas;
}

// F2DI runtime-блоб: IconHeader + IconImageEntry[N] + конкатенированный RGBA8.
inline std::vector<uint8_t> BuildFico(const std::vector<Image>& imgs) {
    using namespace Fire2D::IO;
    const uint16_t n = (uint16_t)imgs.size();
    const size_t entriesOff = sizeof(IconHeader);
    const size_t dataStart  = entriesOff + (size_t)n * sizeof(IconImageEntry);

    size_t total = dataStart;
    for (const auto& im : imgs) total += (size_t)im.w * im.h * 4;

    std::vector<uint8_t> blob(total, 0);
    IconHeader h{};
    std::memcpy(h.magic, kIconBinaryMagic, 4);
    h.version = kIconBinaryVersion; h.count = n; h.reserved = 0;
    std::memcpy(blob.data(), &h, sizeof(h));

    size_t cursor = dataStart;
    for (uint16_t i = 0; i < n; ++i) {
        IconImageEntry e{};
        e.width = (uint16_t)imgs[i].w; e.height = (uint16_t)imgs[i].h;
        e.dataOffset = (uint32_t)cursor;
        std::memcpy(blob.data() + entriesOff + (size_t)i * sizeof(IconImageEntry),
                    &e, sizeof(e));
        std::memcpy(blob.data() + cursor, imgs[i].rgba.data(),
                    (size_t)imgs[i].w * imgs[i].h * 4);
        cursor += (size_t)imgs[i].w * imgs[i].h * 4;
    }
    return blob;
}

} // namespace Fire2D::IO::Icon
