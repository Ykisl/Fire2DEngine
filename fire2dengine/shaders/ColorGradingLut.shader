// ColorGradingLut - запекание цветокоррекции и тонмаппера в LUT (Unity URP
// LutBuilderHdr). Override'ы объёмов ColorAdjustments (цветовой фильтр, контраст,
// насыщенность) и Tonemapping превращаются в таблицу N^3; FinalPost берёт из неё
// цвет одной выборкой и о самих эффектах ничего не знает. Новый override цвета
// (баланс белого, кривые, lift/gamma/gain) добавляется только сюда.
//
// Раскладка - 3D-таблица в 2D-полосе N*N x N: срезы по синему идут блоками по X,
// внутри среза X - красный, Y - зелёный. Вход таблицы - цвет кадра в LogC (ARRI
// EI 800, как Unity), сдвинутом так, что чёрный - ровно узел 0: узлы покрывают
// linear 0..~59, HDR-яркость не обрезается, чёрный остаётся чёрным.
// Координаты - в UV render target'а (i.uv), той же конвенции, что и выборка в
// FinalPost: таблица одинакова на любом бэкенде.
//
// Рисует Graphics::ColorGradingLut - заново только при смене настроек. Порядок
// (как Graphics::GradeColor на CPU, после экспозиции и bloom из FinalPost):
// цветовой фильтр -> контраст вокруг серого 18% -> насыщенность -> тонмаппер.

shader "ColorGradingLut" {

    properties {
        _LutSize     ("LUT size N",                       Float)  = 32
        _ColorFilter ("Color filter",                     Vector) = (1, 1, 1, 1)
        _GradeParams ("Contrast, saturation, tonemapper, contrast on", Vector) = (1, 1, 0, 0)
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float3 pos   : POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = float4(i.pos, 1);
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                // Координата таблицы -> linear, обратная к LinearToLut в FinalPost
                // (сдвинутый LogC: 0 - чёрный, 1 - LogC 1).
                float3 LutToLinear(float3 u) {
                    const float cut = 0.011361, a = 5.555556, b = 0.047996, c = 0.244161,
                                d = 0.386036, e = 5.301883, f = 0.092819;
                    float3 x  = u * (1.0 - f) + f;
                    float3 hi = (pow(10.0, (x - d) / c) - b) / a;
                    float3 lo = (x - f) / e;
                    return lerp(lo, hi, step(e * cut + f, x));
                }

                // --- Тонмапперы (та же математика - Graphics::Tonemap на CPU) ---
                // Khronos PBR Neutral: до ~0.76 - как есть, выше - сжатие пика к 1.
                float3 TonemapNeutral(float3 c) {
                    const float startCompression = 0.8 - 0.04;
                    const float desaturation = 0.15;
                    float x = min(c.r, min(c.g, c.b));
                    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
                    c -= offset;
                    float peak = max(c.r, max(c.g, c.b));
                    if (peak < startCompression) return c;
                    const float d = 1.0 - startCompression;
                    float newPeak = 1.0 - d * d / (peak + d - startCompression);
                    c *= newPeak / peak;
                    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
                    return lerp(c, newPeak.xxx, g);
                }
                // ACES RRT + ODT, аппроксимация S. Hill (матрицы - по строкам).
                float3 TonemapAces(float3 c) {
                    const float3x3 inM  = float3x3(0.59719, 0.35458, 0.04823,
                                                   0.07600, 0.90834, 0.01566,
                                                   0.02840, 0.13383, 0.83777);
                    const float3x3 outM = float3x3( 1.60475, -0.53108, -0.07367,
                                                   -0.10208,  1.10813, -0.00605,
                                                   -0.00327, -0.07276,  1.07602);
                    c = mul(inM, c);
                    float3 a = c * (c + 0.0245786) - 0.000090537;
                    float3 b = c * (0.983729 * c + 0.4329510) + 0.238081;
                    return saturate(mul(outM, a / b));
                }
                // AgX (Sobotka; полином сигмоиды - Wrensch), выход - снова linear.
                float3 TonemapAgX(float3 c) {
                    const float3x3 inset  = float3x3(0.842479062253094, 0.0784335999999992, 0.0792237451477643,
                                                     0.0423282422610123, 0.878468636469772, 0.0791661274605434,
                                                     0.0423756549057051, 0.0784336, 0.879142973793104);
                    const float3x3 outset = float3x3( 1.19687900512017, -0.0980208811401368, -0.0990297440797205,
                                                     -0.0528968517574562, 1.15190312990417, -0.0989611768448433,
                                                     -0.0529716355144438, -0.0980434501171241, 1.15107367264116);
                    const float minEv = -12.47393, maxEv = 4.026069;
                    c = mul(inset, c);
                    c = clamp(log2(max(c, 1e-10)), minEv, maxEv);
                    float3 x  = (c - minEv) / (maxEv - minEv);
                    float3 x2 = x * x, x4 = x2 * x2;
                    c = 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x
                      + 0.4298 * x2 + 0.1191 * x - 0.00232;
                    c = mul(outset, c);
                    return pow(max(c, 0.0), 2.2);
                }

                float4 frag(VsOut i) : SV_TARGET {
                    // Узел таблицы этого текселя: x - (срез синего, красный), y - зелёный.
                    const float n = _LutSize;
                    float2 texel  = floor(i.uv * float2(n * n, n));
                    float  blue   = floor(texel.x / n);
                    float3 coord  = float3(texel.x - blue * n, texel.y, blue) / (n - 1.0);
                    float3 c = LutToLinear(coord);

                    c *= _ColorFilter.rgb;
                    if (_GradeParams.w > 0.5)
                        c = 0.18 * pow(max(c, 1e-6) / 0.18, _GradeParams.x);
                    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
                    c = max(luma + (c - luma) * _GradeParams.y, 0.0);
                    int mode = (int)(_GradeParams.z + 0.5);
                    if (mode == 1)      c = TonemapNeutral(c);
                    else if (mode == 2) c = TonemapAces(c);
                    else if (mode == 3) c = TonemapAgX(c);
                    return float4(c, 1.0);
                }
            }
        }
    }
}
