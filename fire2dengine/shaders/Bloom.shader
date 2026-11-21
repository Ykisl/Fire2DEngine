// Bloom (Graphics::BloomRenderer) - три стадии одного шейдера по keyword'ам:
//   BLOOM_PREFILTER - первое уменьшение HDR-кадра: обрезка вспышек (_Threshold.z),
//                     среднее Карис (группы 2x2 с весом 1/(1+яркость) - одиночный
//                     яркий пиксель не мигает) и мягкий порог (_Threshold.xy);
//   (без keyword'а) - уменьшение вдвое 13 выборками (Jimenez, CoD: AW);
//   BLOOM_UPSAMPLE  - увеличение: тент 3x3 младшего уровня (_MainTex) смешан
//                     с уровнем крупнее (_HighTex): lerp(high, low, _Scatter).
// _TexelSize.xy - размер текселя _MainTex. Полноэкранный квад - уже в NDC.

shader "Bloom" {

    properties {
        _MainTex   ("Source",               2D)     = "black" {}
        _HighTex   ("Higher mip (upsample)", 2D)    = "black" {}
        _TexelSize ("Source texel size",     Vector) = (0, 0, 0, 0)
        _Threshold ("Threshold, knee, clamp", Vector) = (1, 0.5, 65472, 0)
        _Scatter   ("Scatter",               Float)  = 0.7
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            cull   Off
            zwrite off
            ztest  Always

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ BLOOM_PREFILTER
                #pragma multi_compile _ BLOOM_UPSAMPLE

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = float4(i.pos, 1.0);
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float  Luma(float3 c)  { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
                float3 Tap(float2 uv) {
                    float3 c = _MainTex.Sample(_MainTex_sampler, uv).rgb;
                #ifdef BLOOM_PREFILTER
                    c = min(max(c, 0.0), _Threshold.z);   // вспышки и NaN не разносятся по ореолу
                #endif
                    return c;
                }

                float3 Downsample(float2 uv) {
                    float2 t = _TexelSize.xy;
                    float3 a = Tap(uv + t * float2(-2.0,  2.0));
                    float3 b = Tap(uv + t * float2( 0.0,  2.0));
                    float3 c = Tap(uv + t * float2( 2.0,  2.0));
                    float3 d = Tap(uv + t * float2(-2.0,  0.0));
                    float3 e = Tap(uv);
                    float3 f = Tap(uv + t * float2( 2.0,  0.0));
                    float3 g = Tap(uv + t * float2(-2.0, -2.0));
                    float3 h = Tap(uv + t * float2( 0.0, -2.0));
                    float3 k = Tap(uv + t * float2( 2.0, -2.0));
                    float3 j = Tap(uv + t * float2(-1.0,  1.0));
                    float3 l = Tap(uv + t * float2( 1.0,  1.0));
                    float3 m = Tap(uv + t * float2(-1.0, -1.0));
                    float3 n = Tap(uv + t * float2( 1.0, -1.0));
                #ifdef BLOOM_PREFILTER
                    float3 g0 = (j + l + m + n) * 0.25;
                    float3 g1 = (a + b + d + e) * 0.25;
                    float3 g2 = (b + c + e + f) * 0.25;
                    float3 g3 = (d + e + g + h) * 0.25;
                    float3 g4 = (e + f + h + k) * 0.25;
                    float w0 = 0.5   / (1.0 + Luma(g0));
                    float w1 = 0.125 / (1.0 + Luma(g1));
                    float w2 = 0.125 / (1.0 + Luma(g2));
                    float w3 = 0.125 / (1.0 + Luma(g3));
                    float w4 = 0.125 / (1.0 + Luma(g4));
                    return (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
                #else
                    return e * 0.125 + (a + c + g + k) * 0.03125 + (b + d + f + h) * 0.0625
                         + (j + l + m + n) * 0.125;
                #endif
                }

                // Мягкий порог: ниже threshold - knee ничего, в полосе knee - квадратичный
                // вход, выше - всё, что сверх порога.
                float3 Threshold(float3 c) {
                    float br   = max(c.r, max(c.g, c.b));
                    float knee = _Threshold.x * _Threshold.y + 1e-5;
                    float soft = clamp(br - _Threshold.x + knee, 0.0, 2.0 * knee);
                    soft = soft * soft / (4.0 * knee);
                    return c * (max(soft, br - _Threshold.x) / max(br, 1e-5));
                }

                float3 Upsample(float2 uv) {
                    float2 t = _TexelSize.xy;
                    float3 s = Tap(uv) * 4.0;
                    s += (Tap(uv + t * float2(-1.0, 0.0)) + Tap(uv + t * float2(1.0, 0.0))
                        + Tap(uv + t * float2(0.0, -1.0)) + Tap(uv + t * float2(0.0, 1.0))) * 2.0;
                    s += Tap(uv + t * float2(-1.0, -1.0)) + Tap(uv + t * float2(1.0, -1.0))
                       + Tap(uv + t * float2(-1.0,  1.0)) + Tap(uv + t * float2(1.0,  1.0));
                    float3 low  = s * (1.0 / 16.0);
                    float3 high = _HighTex.Sample(_HighTex_sampler, uv).rgb;
                    return lerp(high, low, _Scatter);
                }

                float4 frag(VsOut i) : SV_TARGET {
                #ifdef BLOOM_UPSAMPLE
                    return float4(Upsample(i.uv), 1.0);
                #elif defined(BLOOM_PREFILTER)
                    return float4(Threshold(Downsample(i.uv)), 1.0);
                #else
                    return float4(Downsample(i.uv), 1.0);
                #endif
                }
            }
        }
    }
}
