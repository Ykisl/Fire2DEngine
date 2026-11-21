// Экранное затенение окружением (Graphics::AmbientOcclusionRenderer) - три стадии
// одного шейдера по keyword'ам:
//   (без keyword'а) - GTAO (Jimenez 2016, как XeGTAO): по каждому пикселю - срезы
//                     полусферы вокруг нормали, в каждом - горизонты в обе стороны
//                     по глубине (_DepthTex), видимая дуга с учётом нормали
//                     (_NormalsTex). Выход: r - видимость 0..1, g - глубина вида (м);
//   AO_BLUR         - размытие вдоль _BlurDir с весом по близости глубины (край
//                     предмета не размазывается на фон);
//   AO_UPSAMPLE     - в полное разрешение: 4 соседа с весом по глубине пикселя,
//                     степень intensity; выход r - на окружающий свет, g - на прямой.
// Глубина и нормали - проход Render::DepthNormalsPass экранной камеры. Полноэкранный
// квад - уже в NDC. _InvProj0..3 - столбцы обратной проекции камеры.

shader "AmbientOcclusion" {

    properties {
        _MainTex         ("Source",                               2D)     = "white" {}
        _NormalsTex      ("View-space normals",                   2D)     = "gray" {}
        _DepthTex        ("Depth",                                2D)     = "white" {}
        _TexelSize       ("Full-res texel size",                  Vector) = (0, 0, 0, 0)
        _SourceTexelSize ("Source texel size",                    Vector) = (0, 0, 0, 0)
        _AOParams        ("Radius, intensity, direct, falloff",   Vector) = (0.5, 1, 0.25, 0.6)
        _AOParams2       ("Slices, steps, max distance, z01",     Vector) = (3, 6, 120, 0)
        _ProjParams      ("P00, P11, ortho, max radius px",       Vector) = (1, 1, 0, 256)
        _InvProj0        ("Inverse projection c0",                Vector) = (1, 0, 0, 0)
        _InvProj1        ("Inverse projection c1",                Vector) = (0, 1, 0, 0)
        _InvProj2        ("Inverse projection c2",                Vector) = (0, 0, 1, 0)
        _InvProj3        ("Inverse projection c3",                Vector) = (0, 0, 0, 1)
        _BlurDir         ("Blur direction (source texels)",       Vector) = (1, 0, 0, 0)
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
                #pragma multi_compile _ AO_BLUR
                #pragma multi_compile _ AO_UPSAMPLE

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = float4(i.pos, 1.0);
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                static const float kPi     = 3.14159265;
                static const float kHalfPi = 1.57079633;
                static const float kSky    = 1e6;   // глубина "нет поверхности"

                float RawDepth(float2 targetUv) {
                    return _DepthTex.SampleLevel(_DepthTex_sampler, targetUv, 0.0).r;
                }

                // Точка в пространстве камеры по экранным UV (низ-лево = 0) и глубине окна.
                float3 ViewPosition(float2 screenUv, float d) {
                    float  z = _AOParams2.w > 0.5 ? d : d * 2.0 - 1.0;
                    float2 c = screenUv * 2.0 - 1.0;
                    float4 p = _InvProj0 * c.x + _InvProj1 * c.y + _InvProj2 * z + _InvProj3;
                    return p.xyz / p.w;
                }

                // Центр текселя полного разрешения: позиция восстанавливается ровно там,
                // где лежит прочитанная глубина (иначе на наклонной поверхности точка уходит
                // под неё - ложное затенение; половинный пиксель - между четырьмя текселями).
                float2 SnapTargetUv(float2 uv) {
                    return (floor(uv * _TexelSize.zw) + 0.5) * _TexelSize.xy;
                }

                float3 ViewPositionAt(float2 screenUv) {
                    float2 t = SnapTargetUv(ScreenToTargetUV(screenUv));
                    return ViewPosition(TargetToScreenUV(t), RawDepth(t));
                }

                // Шум по пикселю (interleaved gradient noise) - поворот срезов и сдвиг шагов.
                float Noise(float2 pixel) {
                    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
                }

                float FastAcos(float x) {
                    float a = abs(x);
                    float r = (-0.156583 * a + kHalfPi) * sqrt(1.0 - a);
                    return x >= 0.0 ? r : kPi - r;
                }

                float4 Gtao(float2 targetUv, float2 pixel) {
                    targetUv = SnapTargetUv(targetUv);
                    float d = RawDepth(targetUv);
                    if (d >= 0.999999) return float4(1.0, kSky, 0.0, 1.0);
                    float2 suv  = TargetToScreenUV(targetUv);
                    float3 P    = ViewPosition(suv, d);
                    float3 N    = normalize(_NormalsTex.SampleLevel(_NormalsTex_sampler, targetUv, 0.0).xyz * 2.0 - 1.0);
                    float  viewZ = -P.z;
                    bool   ortho = _ProjParams.z > 0.5;
                    float3 V     = ortho ? float3(0.0, 0.0, 1.0) : normalize(-P);

                    float radius     = _AOParams.x;
                    float pxPerMeter = _ProjParams.y * 0.5 * _TexelSize.w / (ortho ? 1.0 : max(viewZ, 1e-3));
                    float radiusPx   = min(radius * pxPerMeter, _ProjParams.w);
                    if (radiusPx < 1.0) return float4(1.0, viewZ, 0.0, 1.0);

                    // Вклад соседа гаснет на последней доле радиуса (falloff).
                    float falloffRange = max(_AOParams.w, 1e-3) * radius;
                    float falloffMul   = -1.0 / falloffRange;
                    float falloffAdd   = (radius - falloffRange) / falloffRange + 1.0;

                    int   slices     = (int)_AOParams2.x;
                    int   steps      = (int)_AOParams2.y;
                    float sliceNoise = Noise(pixel);
                    float stepNoise  = Noise(pixel + float2(13.0, 41.0));
                    float visibility = 0.0;
                    for (int s = 0; s < slices; ++s) {
                        float  phi      = ((float)s + sliceNoise) * kPi / (float)slices;
                        float2 omega    = float2(cos(phi), sin(phi));
                        float3 dirV     = float3(omega, 0.0);
                        float3 orthoDir = dirV - dot(dirV, V) * V;
                        float3 axis     = normalize(cross(orthoDir, V));
                        float3 projN    = N - axis * dot(N, axis);
                        float  projLen  = length(projN);
                        float  cosN     = saturate(dot(projN, V) / max(projLen, 1e-4));
                        float  n        = (dot(orthoDir, projN) >= 0.0 ? 1.0 : -1.0) * FastAcos(cosN);

                        // Горизонты: со стороны +omega (0) и -omega (1).
                        float low0 = cos(n + kHalfPi);
                        float low1 = cos(n - kHalfPi);
                        float h0c  = low0;
                        float h1c  = low1;
                        for (int k = 0; k < steps; ++k) {
                            float t = ((float)k + stepNoise) / (float)steps;
                            t *= t;                                         // гуще у пикселя
                            float2 off = omega * (t * (radiusPx - 1.0) + 1.0) * _TexelSize.xy;

                            float3 d0 = ViewPositionAt(suv + off) - P;
                            float3 d1 = ViewPositionAt(suv - off) - P;
                            float  l0 = length(d0);
                            float  l1 = length(d1);
                            float  c0 = dot(d0, V) / max(l0, 1e-5);
                            float  c1 = dot(d1, V) / max(l1, 1e-5);
                            c0 = lerp(low0, c0, saturate(l0 * falloffMul + falloffAdd));
                            c1 = lerp(low1, c1, saturate(l1 * falloffMul + falloffAdd));
                            h0c = max(h0c, c0);
                            h1c = max(h1c, c1);
                        }
                        float h0 = n + clamp(FastAcos(h0c) - n, -kHalfPi, kHalfPi);
                        float h1 = n + clamp(-FastAcos(h1c) - n, -kHalfPi, kHalfPi);
                        float sinN = sin(n);
                        float arc0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - n)) * 0.25;
                        float arc1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - n)) * 0.25;
                        visibility += projLen * (arc0 + arc1);
                    }
                    visibility = saturate(visibility / (float)slices);

                    // Вдали плавно гаснет (maxDistance): мелкий радиус там - шум.
                    float maxD = max(_AOParams2.z, 1e-3);
                    visibility = lerp(visibility, 1.0, saturate((viewZ - maxD * 0.8) / (maxD * 0.2)));
                    return float4(visibility, viewZ, 0.0, 1.0);
                }

                float DepthWeight(float tapZ, float z) {
                    return exp(-abs(tapZ - z) / (z * 0.03 + 1e-3));
                }

                float4 Blur(float2 uv) {
                    float2 c   = _MainTex.SampleLevel(_MainTex_sampler, uv, 0.0).rg;
                    if (c.g >= kSky * 0.5) return float4(1.0, kSky, 0.0, 1.0);
                    float2 dir = _BlurDir.xy * _SourceTexelSize.xy;
                    float  sum = c.r, wsum = 1.0;
                    [unroll] for (int k = 1; k <= 3; ++k) {
                        float g = exp(-(float)(k * k) / 8.0);
                        float2 a = _MainTex.SampleLevel(_MainTex_sampler, uv + dir * (float)k, 0.0).rg;
                        float2 b = _MainTex.SampleLevel(_MainTex_sampler, uv - dir * (float)k, 0.0).rg;
                        float wa = g * DepthWeight(a.g, c.g);
                        float wb = g * DepthWeight(b.g, c.g);
                        sum += a.r * wa + b.r * wb;
                        wsum += wa + wb;
                    }
                    return float4(sum / wsum, c.g, 0.0, 1.0);
                }

                float4 Upsample(float2 uv) {
                    float d = RawDepth(uv);
                    if (d >= 0.999999) return float4(1.0, 1.0, 1.0, 1.0);
                    float z = -ViewPosition(TargetToScreenUV(uv), d).z;

                    // 4 ближайших текселя AO (билинейная опора) с весом по глубине.
                    float2 base = uv * _SourceTexelSize.zw - 0.5;
                    float2 f    = frac(base);
                    float2 t0   = (floor(base) + 0.5) * _SourceTexelSize.xy;
                    float  sum = 0.0, wsum = 0.0;
                    [unroll] for (int y = 0; y < 2; ++y) {
                        [unroll] for (int x = 0; x < 2; ++x) {
                            float2 tap = _MainTex.SampleLevel(_MainTex_sampler,
                                                              t0 + float2((float)x, (float)y) * _SourceTexelSize.xy, 0.0).rg;
                            float  bw  = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
                            float  w   = (bw + 1e-3) * DepthWeight(tap.g, z);
                            sum  += tap.r * w;
                            wsum += w;
                        }
                    }
                    float ao     = pow(saturate(sum / max(wsum, 1e-5)), max(_AOParams.y, 0.0));
                    float direct = lerp(1.0, ao, saturate(_AOParams.z));
                    return float4(ao, direct, 1.0, 1.0);
                }

                float4 frag(VsOut i) : SV_TARGET {
                #if defined(AO_UPSAMPLE)
                    return Upsample(i.uv);
                #elif defined(AO_BLUR)
                    return Blur(i.uv);
                #else
                    return Gtao(i.uv, i.pos.xy);
                #endif
                }
            }
        }
    }
}
