// FinalPost - финальный проход кадра в backbuffer (Unity URP UberPost + FinalPost в
// одном проходе): кадр сцены после стека пост-обработки -> экран. Что делать,
// решают keyword'ы - движок (Application::PresentFrame, Graphics::ApplyFinalGrading)
// включает только нужное, выключенное в вариант не попадает:
//
//   _SHARP_UPSCALE   sharp bilinear для нецелого масштаба пиксель-арта
//                    (PresentScaling::Fit / Stretch): внутри текселя - его центр,
//                    переход к соседу - только в выходном пикселе на стыке.
//                    _SharpTexel: xy - размер _MainTex в текселях, zw - выходных
//                    пикселей на тексель (>= 1). Нужен Linear-фильтр текстуры.
//   _COLOR_GRADING   экспозиция (_Exposure = 2^EV) и выборка из LUT цветокоррекции
//                    (ColorGradingLut: override'ы ColorAdjustments / Tonemapping
//                    запечены туда) - сами эффекты этот шейдер не знает.
//   _BLOOM           + ореол (_BloomTex от BloomRenderer * _BloomColor) - после
//                    экспозиции, до LUT.
//   _LINEAR_TO_SRGB  кодирование linear -> sRGB, когда backbuffer не делает его сам.
//
// Без keyword'ов - копия бит в бит. Fullscreen quad уже в clip-space (NDC -1..1),
// камера не участвует.

shader "FinalPost" {

    properties {
        _MainTex    ("Scene",                                      2D)     = "white" {}
        _BloomTex   ("Bloom",                                      2D)     = "black" {}
        _LutTex     ("Color grading LUT",                          2D)     = "black" {}
        _BloomColor ("Bloom tint * intensity",                     Vector) = (0, 0, 0, 0)
        _LutParams  ("LUT: 1/width, 1/height, size - 1",           Vector) = (0, 0, 0, 0)
        _Exposure   ("Exposure multiplier",                        Float)  = 1.0
        _SharpTexel ("Sharp bilinear: texels xy, pixels per texel zw", Vector) = (0, 0, 1, 1)
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            // Нет строки blend → opaque. cull/zwrite off - fullscreen.
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ _SHARP_UPSCALE
                #pragma multi_compile _ _COLOR_GRADING
                #pragma multi_compile _ _BLOOM
                #pragma multi_compile _ _LINEAR_TO_SRGB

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
                    o.pos   = float4(i.pos, 1);   // уже clip-space NDC
                    o.uv    = i.uv;
                    o.color = i.color;            // прокидываем, чтобы COLOR-вход не вырезался
                    return o;
                }

                float3 LinearToSrgb(float3 c) {
                    float3 lo = c * 12.92;
                    float3 hi = 1.055 * pow(c, float3(1.0/2.4, 1.0/2.4, 1.0/2.4)) - 0.055;
                    return lerp(lo, hi, step(float3(0.0031308, 0.0031308, 0.0031308), c));
                }

                // Позиция в текселе сдвигается к центру везде, кроме полосы шириной
                // в один выходной пиксель у границы - там линейный переход к соседу.
                float2 SharpUv(float2 uv) {
                    float2 texel = uv * _SharpTexel.xy;
                    float2 base  = floor(texel);
                    float2 d     = texel - base - 0.5;
                    float2 inner = 0.5 - 0.5 / _SharpTexel.zw;
                    float2 f     = (d - clamp(d, -inner, inner)) * _SharpTexel.zw + 0.5;
                    return (base + f) / _SharpTexel.xy;
                }

                // Вход таблицы ColorGradingLut: ARRI LogC (EI 800), как Unity, сдвинутый так,
                // что чёрный - ровно узел 0 (без сдвига LogC(0) = 0.093 лежит между узлами,
                // и соседний узел поднимал бы чёрный до ~2/255).
                float3 LinearToLut(float3 x) {
                    const float cut = 0.011361, a = 5.555556, b = 0.047996, c = 0.244161,
                                d = 0.386036, e = 5.301883, f = 0.092819;
                    x = max(x, 0.0);
                    float3 hi = c * log10(a * x + b) + d;
                    float3 lo = e * x + f;
                    return (lerp(lo, hi, step(cut, x)) - f) / (1.0 - f);
                }

                // 3D-таблица в 2D-полосе (Unity ApplyLut2D): узлы по красному и зелёному -
                // фильтр текстуры, между срезами синего - две выборки и lerp.
                float3 ApplyLut(float3 linearColor) {
                    float3 uvw   = saturate(LinearToLut(linearColor));
                    uvw.z       *= _LutParams.z;
                    float  shift = floor(uvw.z);
                    float2 uv    = uvw.xy * _LutParams.z * _LutParams.xy + _LutParams.xy * 0.5;
                    uv.x        += shift * _LutParams.y;   // срез - N текселей = 1/N ширины
                    float3 a = _LutTex.Sample(_LutTex_sampler, uv).rgb;
                    float3 b = _LutTex.Sample(_LutTex_sampler, uv + float2(_LutParams.y, 0.0)).rgb;
                    return lerp(a, b, uvw.z - shift);
                }

                float4 frag(VsOut i) : SV_TARGET {
                #ifdef _SHARP_UPSCALE
                    float4 c = _MainTex.Sample(_MainTex_sampler, SharpUv(i.uv));
                #else
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv);
                #endif
                #ifdef _COLOR_GRADING
                    c.rgb *= _Exposure;
                #endif
                #ifdef _BLOOM
                    c.rgb += _BloomTex.Sample(_BloomTex_sampler, i.uv).rgb * _BloomColor.rgb;
                #endif
                #ifdef _COLOR_GRADING
                    c.rgb = ApplyLut(c.rgb);
                #endif
                #ifdef _LINEAR_TO_SRGB
                    c.rgb = LinearToSrgb(c.rgb);
                #endif
                    return c;
                }
            }
        }
    }
}
