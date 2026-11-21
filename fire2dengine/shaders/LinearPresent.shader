// Linear-пайплайн present-pass: блит scene-RT в backbuffer, опционально
// кодируя sRGB OETF (linear->sRGB на store), когда backbuffer НЕ кодирует
// аппаратно (GLES3/WebGL2 = true → нужен; будущий _SRGB swapchain = false).
//
// Fullscreen quad уже в clip-space (NDC -1..1) - позиции передаются в
// SV_POSITION напрямую, БЕЗ u_ViewProj (камера тут не участвует).
//
// _ApplyOETF: >0.5 = кодировать в шейдере (дефолт GLES3); <=0.5 = passthrough
//             (когда swapchain кодирует на store сам).
//
// _SharpTexel: sharp bilinear для нецелого масштаба пиксель-арта (present при
//             PresentScaling::Fit/Stretch). xy = размер _MainTex в текселях,
//             zw = выходных пикселей на тексель (>= 1); z = 0 - выключено (дефолт).
//             Внутри текселя сэмплится его центр (пиксель чёткий, все одного
//             размера), линейный переход - только в выходном пикселе на стыке
//             текселей. Нужен Linear-фильтр текстуры.
//
// _Grade: >0.5 - финальная обработка HDR-кадра камеры (CameraPostProcessing,
//             Graphics::ApplyFinalGrading): экспозиция (_Exposure = 2^EV), +
//             bloom (_BloomTex * _BloomColor), цветовой фильтр, контраст вокруг
//             серого 18% и насыщенность (_GradeParams.xy), тонмаппер (.z: 0 нет,
//             1 Khronos PBR Neutral, 2 ACES (Hill), 3 AgX) - до OETF. 0 (дефолт) -
//             копия бит в бит (Graphics::Blit). CPU-эталон - Graphics::GradeColor.
//
// Это движковый built-in (как Sprite/Line/SDF_Text): HLSL → Fire2DShaderc →
// мульти-таргет .fgs (EMBED kShader_LinearPresent). Никакого backend-
// специфичного GLSL в C++ - present-pass портируется на Vulkan/D3D/Metal
// автоматически.

shader "LinearPresent" {

    properties {
        _MainTex   ("Scene Texture",   2D)    = "white" {}
        _ApplyOETF ("Apply sRGB OETF", Float) = 1.0
        _SharpTexel ("Sharp bilinear: texels xy, pixels per texel zw", Vector) = (0, 0, 0, 0)
        _BloomTex    ("Bloom",                         2D)     = "black" {}
        _Grade       ("Final grading on",              Float)  = 0.0
        _Exposure    ("Exposure multiplier",           Float)  = 1.0
        _BloomColor  ("Bloom tint * intensity",        Vector) = (0, 0, 0, 0)
        _ColorFilter ("Color filter",                  Vector) = (1, 1, 1, 1)
        _GradeParams ("Contrast, saturation, tonemapper, contrast on", Vector) = (1, 1, 0, 0)
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            // Нет строки blend → opaque (1:1 копия). cull/zwrite off - fullscreen.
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
                    o.pos   = float4(i.pos, 1);   // уже clip-space NDC
                    o.uv    = i.uv;
                    o.color = i.color;               // прокидываем, чтобы COLOR-вход не вырезался
                    return o;
                }

                float3 linToSrgb(float3 c) {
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
                float3 Grade(float3 c, float2 uv) {
                    c *= _Exposure;
                    c += _BloomTex.Sample(_BloomTex_sampler, uv).rgb * _BloomColor.rgb;
                    c *= _ColorFilter.rgb;
                    if (_GradeParams.w > 0.5)
                        c = 0.18 * pow(max(c, 1e-6) / 0.18, _GradeParams.x);
                    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
                    c = max(luma + (c - luma) * _GradeParams.y, 0.0);
                    int mode = (int)(_GradeParams.z + 0.5);
                    if (mode == 1) c = TonemapNeutral(c);
                    else if (mode == 2) c = TonemapAces(c);
                    else if (mode == 3) c = TonemapAgX(c);
                    return c;
                }
                float4 frag(VsOut i) : SV_TARGET {
                    float2 uv = _SharpTexel.z > 0.0 ? SharpUv(i.uv) : i.uv;
                    float4 c = _MainTex.Sample(_MainTex_sampler, uv);
                    if (_Grade > 0.5) c.rgb = Grade(c.rgb, i.uv);
                    if (_ApplyOETF > 0.5) c.rgb = linToSrgb(c.rgb);
                    return c;
                }
            }
        }
    }
}
