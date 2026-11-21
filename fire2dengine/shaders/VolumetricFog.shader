// Объёмный туман (Graphics::VolumetricFog) - два прохода одного шейдера:
//   (без keyword'а)  марш лучей на пониженном разрешении: rgb - рассеянный
//                    свет, a - пропускание (см. VolumetricFog.h);
//   FOG_COMPOSITE    сборка: повышение разрешения по глубине, кадр * пропускание
//                    + рассеяние + свечение ярких поверхностей.
// Полноэкранный квад - уже в NDC; _MainTex - кадр, глубина - _CameraDepthTexture.

shader "VolumetricFog" {

    properties {
        _MainTex            ("Scene",                 2D)     = "black" {}
        _CameraDepthTexture ("Camera depth",          2D)     = "white" {}
        _FogTex             ("Fog (light, transmit)", 2D)     = "black" {}
        _SceneGlow          ("Blurred scene",         2D)     = "black" {}
        _FogAlbedo          ("Albedo",                Color)  = (1, 1, 1, 1)
        _FogDensity         ("Density, global, base height, falloff", Vector) = (0.12, 0.004, 0, 1.5)
        _FogNoise           ("Height noise, scale, intensity",       Vector) = (1.2, 0.25, 0.85, 0)
        _FogWind            ("Wind",                                 Vector) = (0.35, 0.05, -0.5, 0)
        _FogLight           ("Anisotropy, light, ambient, scene",    Vector) = (0.55, 1, 1, 0.35)
        _FogMarch           ("Max distance, steps",                  Vector) = (300, 48, 0, 0)
        _FogTexel           ("Fog texel",                            Vector) = (0, 0, 0, 0)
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
                #pragma multi_compile _ FOG_COMPOSITE

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = float4(i.pos, 1.0);
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float SceneDepth(float2 uv) {
                    return _CameraDepthTexture.SampleLevel(_CameraDepthTexture_sampler, uv, 0.0).r;
                }

            #if defined(FOG_COMPOSITE)
                float4 frag(VsOut i) : SV_TARGET {
                    float3 scene = _MainTex.Sample(_MainTex_sampler, i.uv).rgb;
                    float  d0    = LinearEyeDepth(SceneDepth(i.uv));
                    // Повышение разрешения: 4x4 соседа марша, вес - близость к
                    // точке (гаусс) и к её глубине (край предмета не берёт туман фона).
                    float2 lowPos = i.uv * _FogTexel.zw - 0.5;
                    float2 base   = floor(lowPos);
                    float4 acc    = float4(0.0, 0.0, 0.0, 0.0);
                    float  wsum   = 0.0;
                    float4 nearest = float4(0.0, 0.0, 0.0, 1.0);
                    float  best   = 1e9;
                    [unroll] for (int y = -1; y <= 2; ++y)
                    [unroll] for (int x = -1; x <= 2; ++x) {
                        float2 tc  = base + float2(x, y);
                        float2 tuv = (tc + 0.5) * _FogTexel.xy;
                        float4 f   = _FogTex.SampleLevel(_FogTex_sampler, tuv, 0.0);
                        float  dk  = LinearEyeDepth(SceneDepth(tuv));
                        float2 dd  = tc - lowPos;
                        float  rel = abs(dk - d0) / (0.02 * d0 + 0.05);
                        float  w   = exp(-dot(dd, dd) * 0.8) * exp(-rel * rel);
                        acc  += f * w;
                        wsum += w;
                        if (rel < best) { best = rel; nearest = f; }
                    }
                    float4 fog = wsum > 1e-4 ? acc / wsum : nearest;
                    float3 glow = _SceneGlow.Sample(_SceneGlow_sampler, i.uv).rgb;
                    float3 color = scene * fog.a + fog.rgb + glow * (1.0 - fog.a) * _FogLight.w;
                    return float4(color, 1.0);
                }
            #else
                float Hash3(float3 p) {
                    p = frac(p * 0.3183099 + 0.1);
                    p *= 17.0;
                    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
                }
                float Noise3(float3 x) {
                    float3 i = floor(x), f = frac(x);
                    f = f * f * (3.0 - 2.0 * f);
                    return lerp(lerp(lerp(Hash3(i), Hash3(i + float3(1, 0, 0)), f.x),
                                     lerp(Hash3(i + float3(0, 1, 0)), Hash3(i + float3(1, 1, 0)), f.x), f.y),
                                lerp(lerp(Hash3(i + float3(0, 0, 1)), Hash3(i + float3(1, 0, 1)), f.x),
                                     lerp(Hash3(i + float3(0, 1, 1)), Hash3(i + float3(1, 1, 1)), f.x), f.y), f.z);
                }

                // Плотность: слой у земли с волнистым верхом, клубы шума, ветер.
                float FogDensity(float3 p) {
                    float3 q = (p + _FogWind.xyz * u_Time.y) * _FogNoise.y;
                    float  n = Noise3(q) * 0.55 + Noise3(q * 2.31 + 11.7) * 0.3 + Noise3(q * 5.17 + 3.1) * 0.15;
                    float  h = p.y - _FogDensity.z + (n - 0.5) * 2.0 * _FogNoise.x;
                    float  layer  = exp(-max(h, 0.0) / _FogDensity.w);
                    float  clumps = lerp(1.0, saturate(n * 2.0 - 0.2) * 1.7, _FogNoise.z);
                    return _FogDensity.x * layer * clumps + _FogDensity.y;
                }

                // Отрезок луча [x, y], где источник может светить (x >= y - нигде):
                // сфера range у point/spot, у spot ещё его конус (выпуклый - один
                // отрезок): f(t) = (ca + t da)^2 - cos^2 |CO + t d|^2 >= 0 на
                // передней половине (ca + t da >= 0). Directional - весь луч.
                float2 LightSpan(int li, float3 dir, float dist) {
                    float2 span = float2(0.0, dist);
                    float4 lp = u_LightPosition[li];
                    if (lp.w < 0.5) return span;
                    float4 at = u_LightAttenuation[li];
                    float3 co = u_CameraPos - lp.xyz;
                    float  b  = dot(co, dir);
                    float  c  = dot(co, co) - (at.x > 0.0 ? 1.0 / at.x : 1e12);
                    float  ds = b * b - c;
                    if (ds <= 0.0) return float2(1.0, 0.0);
                    float  sq = sqrt(ds);
                    span = float2(max(span.x, -b - sq), min(span.y, -b + sq));
                    if (at.y <= 0.0) return span;                     // point - без конуса

                    const float kInf = 1e9;
                    float3 a  = -u_LightSpotDir[li].xyz;              // ось луча от прожектора
                    float  k  = -at.z / at.y;                         // cos внешнего угла
                    k *= k;
                    float  da = dot(dir, a), ca = dot(co, a);
                    // Передняя половина: ca + t da >= 0.
                    float2 h = abs(da) < 1e-6 ? (ca >= 0.0 ? float2(-kInf, kInf) : float2(1.0, 0.0))
                             : (da > 0.0 ? float2(-ca / da, kInf) : float2(-kInf, -ca / da));
                    float A = da * da - k;
                    float B = 2.0 * (da * ca - k * dot(dir, co));
                    float C = ca * ca - k * dot(co, co);
                    float2 cone;
                    if (abs(A) < 1e-6) {
                        cone = abs(B) < 1e-6 ? (C >= 0.0 ? float2(-kInf, kInf) : float2(1.0, 0.0))
                             : (B > 0.0 ? float2(-C / B, kInf) : float2(-kInf, -C / B));
                        cone = float2(max(cone.x, h.x), min(cone.y, h.y));
                    } else {
                        float disc = B * B - 4.0 * A * C;
                        if (A < 0.0) {
                            if (disc < 0.0) return float2(1.0, 0.0);
                            float r = sqrt(disc);
                            float r0 = (-B + r) / (2.0 * A), r1 = (-B - r) / (2.0 * A);
                            cone = float2(max(min(r0, r1), h.x), min(max(r0, r1), h.y));
                        } else if (disc < 0.0) {
                            cone = h;                                 // весь луч в двойном конусе
                        } else {
                            float r = sqrt(disc);
                            float r0 = (-B - r) / (2.0 * A), r1 = (-B + r) / (2.0 * A);
                            // Вне корней - две половины двойного конуса; передняя - по ходу оси.
                            cone = da > 0.0 ? float2(max(r1, h.x), h.y) : float2(h.x, min(r0, h.y));
                        }
                    }
                    return float2(max(span.x, cone.x), min(span.y, cone.y));
                }

                // Хеньи-Гринстейн, нормирован на изотропную (= 1).
                float Phase(float cosTheta, float g) {
                    float g2 = g * g;
                    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float2 suv = TargetToScreenUV(i.uv);
                    float  raw = SceneDepth(i.uv);
                    float4 farP = mul(u_InvViewProj, float4(suv * 2.0 - 1.0, 1.0, 1.0));
                    float3 dir  = normalize(farP.xyz / farP.w - u_CameraPos);
                    float  along = max(dot(dir, u_CameraForward), 1e-3);
                    float  dist  = raw >= 0.99999 ? _FogMarch.x : min(LinearEyeDepth(raw) / along, _FogMarch.x);

                    int    steps  = int(_FogMarch.y);
                    float  jitter = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
                    float3 ambient = (SampleAmbient(float3(0.0, 1.0, 0.0)) + SampleAmbient(float3(0.0, -1.0, 0.0))) * 0.5 * _FogLight.z;
                    float  g = _FogLight.x;
                    // Источники луча - один раз на пиксель, каждый со своим отрезком
                    // луча (сфера range + конус spot): без вклада в туман
                    // (volumetricIntensity = 0) и не задевающие луч - мимо, узкий
                    // луч прожектора считается только на шагах внутри себя.
                    int    count = GetLightCount();
                    int    lights[16];
                    float2 spans[16];
                    int    used = 0;
                    for (int li = 0; li < count; ++li) {
                        if (u_LightColor[li].w <= 0.0) continue;
                        float2 span = LightSpan(li, dir, dist);
                        if (span.x >= span.y) continue;
                        lights[used] = li;
                        spans[used]  = span;
                        ++used;
                    }

                    float3 inscatter = float3(0.0, 0.0, 0.0);
                    float  T = 1.0;
                    float  tPrev = 0.0;
                    [loop] for (int s = 0; s < steps; ++s) {
                        // Чаще у камеры (там клубы крупные и видны), реже вдали.
                        float x  = (float(s) + jitter) / float(steps);
                        float t  = dist * x * x;
                        float dt = t - tPrev;
                        tPrev = t;
                        float3 p = u_CameraPos + dir * t;
                        float sigma = FogDensity(p);
                        if (sigma < 1e-6) continue;
                        float3 light = ambient;
                        // Свет - по перекрытию шага с отрезком источника: точка внутри
                        // перекрытия, вклад - его доля шага (тонкий луч вдали, уже
                        // шага, не проскакивает между выборками).
                        [loop] for (int k = 0; k < used; ++k) {
                            float a0 = max(t - dt, spans[k].x);
                            float a1 = min(t, spans[k].y);
                            if (a1 <= a0) continue;
                            float3 q = u_CameraPos + dir * lerp(a0, a1, jitter);
                            Light l = GetLight(lights[k], q);
                            float atten = min(l.distanceAttenuation, 6.0) * l.shadowAttenuation * l.volumetric
                                        * ((a1 - a0) / dt);
                            light += l.color * atten * Phase(dot(l.direction, dir), g) * _FogLight.y;
                        }
                        float3 S  = light * sigma * _FogAlbedo.rgb;
                        float  Tr = exp(-sigma * dt);
                        inscatter += T * S * (1.0 - Tr) / sigma;
                        T *= Tr;
                        if (T < 0.005) break;
                    }
                    return float4(inscatter, T);
                }
            #endif
            }
        }
    }
}
