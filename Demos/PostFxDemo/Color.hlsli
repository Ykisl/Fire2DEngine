// Color utilities — общий код, импортится в .shader файл через
// `#include "Color.hlsli"`.

// Luminance по ITU-R BT.709 (Rec.709). Стандарт для sRGB-видеоконтента.
float Luminance709(float3 rgb) {
    return dot(rgb, float3(0.2126, 0.7152, 0.0722));
}

// Превратить в чёрно-белое с учётом восприятия яркости.
float3 Desaturate(float3 rgb) {
    float l = Luminance709(rgb);
    return float3(l, l, l);
}

// Radial vignette: возвращает множитель [0..1] на основе позиции UV
// и центра кадра. uv ∈ [0..1], inner — где затемнение начинается,
// outer — где достигает максимума.
float Vignette(float2 uv, float inner, float outer) {
    float2 d = uv - 0.5;
    float r = length(d) * 2.0;       // ~0 в центре, ~1 в углах
    return smoothstep(outer, inner, r);
}
