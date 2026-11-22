#include "Fire2D/Graphics/PostProcess/ColorGrading.h"

#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/PostProcess/Bloom.h"
#include "Fire2D/Graphics/PostProcess/ColorAdjustments.h"
#include "Fire2D/Graphics/PostProcess/ColorGradingLutRenderer.h"
#include "Fire2D/Graphics/PostProcess/Tonemapping.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/Volume/VolumeStack.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Graphics {

namespace {

using Math::Vec3;

float Max3(Vec3 v) { return std::max({ v.x, v.y, v.z }); }
float Min3(Vec3 v) { return std::min({ v.x, v.y, v.z }); }

// Khronos PBR Neutral (спецификация KHR, 2024): до startCompression - как есть
// (минус лёгкий сдвиг теней), выше - сжатие пика к 1 и лёгкое обесцвечивание.
Vec3 Neutral(Vec3 c) {
    const float startCompression = 0.8f - 0.04f;
    const float desaturation     = 0.15f;
    const float x      = Min3(c);
    const float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
    c = c - Vec3{ offset, offset, offset };
    const float peak = Max3(c);
    if (peak < startCompression) return c;
    const float d       = 1.0f - startCompression;
    const float newPeak = 1.0f - d * d / (peak + d - startCompression);
    c = c * (newPeak / peak);
    const float g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);
    return c + (Vec3{ newPeak, newPeak, newPeak } - c) * g;
}

// ACES RRT + ODT, рациональная аппроксимация (S. Hill): вход - linear sRGB,
// матрицы - sRGB -> AP1 (с насыщенностью RRT) и обратно.
Vec3 Mul3(const float m[9], Vec3 v) {   // m - по строкам
    return { m[0] * v.x + m[1] * v.y + m[2] * v.z,
             m[3] * v.x + m[4] * v.y + m[5] * v.z,
             m[6] * v.x + m[7] * v.y + m[8] * v.z };
}

Vec3 Aces(Vec3 c) {
    static const float in[9]  = { 0.59719f, 0.35458f, 0.04823f,
                                  0.07600f, 0.90834f, 0.01566f,
                                  0.02840f, 0.13383f, 0.83777f };
    static const float out[9] = {  1.60475f, -0.53108f, -0.07367f,
                                  -0.10208f,  1.10813f, -0.00605f,
                                  -0.00327f, -0.07276f,  1.07602f };
    c = Mul3(in, c);
    auto fit = [](float v) {
        const float a = v * (v + 0.0245786f) - 0.000090537f;
        const float b = v * (0.983729f * v + 0.4329510f) + 0.238081f;
        return a / b;
    };
    c = { fit(c.x), fit(c.y), fit(c.z) };
    c = Mul3(out, c);
    return { std::clamp(c.x, 0.0f, 1.0f), std::clamp(c.y, 0.0f, 1.0f), std::clamp(c.z, 0.0f, 1.0f) };
}

// AgX (T. Sobotka; полиномиальная аппроксимация сигмоиды - B. Wrensch):
// вход в "inset"-пространство, log2-кодирование [-12.47, 4.03] EV, кривая,
// обратная матрица и гамма 2.2 дисплея -> снова linear.
Vec3 AgX(Vec3 c) {
    static const float inset[9]  = { 0.842479062253094f,  0.0784335999999992f, 0.0792237451477643f,
                                     0.0423282422610123f, 0.878468636469772f,  0.0791661274605434f,
                                     0.0423756549057051f, 0.0784336f,          0.879142973793104f };
    static const float outset[9] = {  1.19687900512017f,  -0.0980208811401368f, -0.0990297440797205f,
                                     -0.0528968517574562f, 1.15190312990417f,   -0.0989611768448433f,
                                     -0.0529716355144438f, -0.0980434501171241f,  1.15107367264116f };
    const float minEv = -12.47393f, maxEv = 4.026069f;
    c = Mul3(inset, c);
    auto curve = [&](float v) {
        v = std::clamp(std::log2(std::max(v, 1e-10f)), minEv, maxEv);
        const float x  = (v - minEv) / (maxEv - minEv);
        const float x2 = x * x, x4 = x2 * x2;
        return 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x
             + 0.4298f * x2 + 0.1191f * x - 0.00232f;
    };
    c = { curve(c.x), curve(c.y), curve(c.z) };
    c = Mul3(outset, c);
    auto lin = [](float v) { return std::pow(std::max(v, 0.0f), 2.2f); };
    return { lin(c.x), lin(c.y), lin(c.z) };
}

} // namespace

Math::Vec3 Tonemap(TonemappingMode mode, Math::Vec3 c) {
    switch (mode) {
        case TonemappingMode::Neutral: return Neutral(c);
        case TonemappingMode::ACES:    return Aces(c);
        case TonemappingMode::AgX:     return AgX(c);
        default:                       return c;
    }
}

bool IsFinalGradingActive(const VolumeStack& v) {
    return IsColorGradingActive(v) || v.Get<Bloom>().IsActive();
}

bool IsColorGradingActive(const VolumeStack& v) {
    return v.Get<ColorAdjustments>().IsActive() || v.Get<Tonemapping>().IsActive();
}

Math::Vec3 GradeColor(const VolumeStack& v, Math::Vec3 c, Math::Vec3 bloom) {
    const ColorAdjustments& adj = v.Get<ColorAdjustments>();
    const Bloom&            bl  = v.Get<Bloom>();
    c = c * std::exp2(adj.postExposure.value);
    const Color tint = bl.tint.value.ToRender();
    c = c + Math::Vec3{ bloom.x * tint.r, bloom.y * tint.g, bloom.z * tint.b } * bl.intensity.value;
    const Color filter = adj.colorFilter.value.ToRender();
    c = { c.x * filter.r, c.y * filter.g, c.z * filter.b };
    if (adj.contrast.value != 0.0f) {
        const float k = 1.0f + adj.contrast.value / 100.0f;
        auto con = [k](float x) { return 0.18f * std::pow(std::max(x, 1e-6f) / 0.18f, k); };
        c = { con(c.x), con(c.y), con(c.z) };
    }
    if (adj.saturation.value != 0.0f) {
        const float s    = 1.0f + adj.saturation.value / 100.0f;
        const float luma = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
        c = { std::max(luma + (c.x - luma) * s, 0.0f), std::max(luma + (c.y - luma) * s, 0.0f),
              std::max(luma + (c.z - luma) * s, 0.0f) };
    }
    return Tonemap(v.Get<Tonemapping>().mode.value, c);
}

void ApplyFinalGrading(Material& m, const VolumeStack* v, const std::shared_ptr<Texture>& bloom,
                       const std::shared_ptr<Texture>& lut) {
    const bool grading = v && lut;
    const bool glow    = v && bloom;
    if (grading) {
        m.EnableKeyword("_COLOR_GRADING");
        m.SetFloat("_Exposure", std::exp2(v->Get<ColorAdjustments>().postExposure.value));
        m.SetTexture("_LutTex", lut, 2);
        constexpr float n = float(ColorGradingLutRenderer::kSize);
        m.SetVec4("_LutParams", { 1.0f / (n * n), 1.0f / n, n - 1.0f, 0.0f });
    } else {
        m.DisableKeyword("_COLOR_GRADING");
    }
    if (glow) {
        const Bloom& bl   = v->Get<Bloom>();
        const Color  tint = bl.tint.value.ToRender();
        m.EnableKeyword("_BLOOM");
        m.SetVec4("_BloomColor", { tint.r * bl.intensity.value, tint.g * bl.intensity.value,
                                   tint.b * bl.intensity.value, 0.0f });
        m.SetTexture("_BloomTex", bloom, 1);
    } else {
        m.DisableKeyword("_BLOOM");
    }
}

} // namespace Fire2D::Graphics
