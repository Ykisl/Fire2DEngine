// Элемент блика в объективе (Graphics::LensFlareRenderer): квад в NDC вокруг
// _FlareXform.xy, процедурная форма (LensFlareShape), сложением в HDR-кадр.
// Видимость источника - в вершинном шейдере: 12 точек диска вокруг источника
// (_FlareOcclusion - радиус в UV экрана) против _CameraDepthTexture: сцена
// дальше источника (_FlareSource.z - его глубина окна) или точка за кадром -
// видна. Полноэкранный квад движка - углы NDC (-1..1).

shader "LensFlare" {

    properties {
        _CameraDepthTexture ("Camera depth",                       2D)     = "white" {}
        _FlareXform         ("Center NDC, cos, sin",               Vector) = (0, 0, 1, 0)
        _FlareSize          ("Radius NDC, aspect, screen h/w",     Vector) = (0.1, 1, 1, 0)
        _FlareColor         ("Color (render, HDR)",                Vector) = (1, 1, 1, 0)
        _FlareShape         ("Shape, sides, softness, ring width", Vector) = (0, 6, 0.5, 0.12)
        _FlareExtra         ("Rays, chromatic",                    Vector) = (12, 0, 0, 0)
        _FlareSource        ("Source UV, depth, occlusion on",     Vector) = (0.5, 0.5, 0, 0)
        _FlareOcclusion     ("Occlusion radius UV",                Vector) = (0.01, 0.01, 0, 0)
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            cull   Off
            zwrite off
            ztest  Always
            blend  One One

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 local : TEXCOORD0; float vis : TEXCOORD1; };

                VsOut vert(VsIn i) {
                    // Квад шире на разнос каналов - внешний канал не обрезается краем.
                    float2 c   = i.pos.xy * (1.0 + abs(_FlareExtra.y));
                    float  r   = _FlareSize.x;
                    float2 p   = c * float2(r * _FlareSize.y, r);
                    float2 rot = float2(p.x * _FlareXform.z - p.y * _FlareXform.w,
                                        p.x * _FlareXform.w + p.y * _FlareXform.z);
                    float vis = 1.0;
                    if (_FlareSource.w > 0.5) {
                        float seen = 0.0;
                        [unroll] for (int k = 0; k < 12; ++k) {
                            float  a   = float(k) * 2.3999632;            // золотой угол
                            float  rr  = sqrt((float(k) + 0.5) / 12.0);
                            float2 suv = _FlareSource.xy + float2(cos(a), sin(a)) * rr * _FlareOcclusion.xy;
                            float  d   = _CameraDepthTexture.SampleLevel(_CameraDepthTexture_sampler,
                                                                         ScreenToTargetUV(saturate(suv)), 0.0).r;
                            float  off = (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) ? 1.0 : 0.0;
                            seen += max(step(_FlareSource.z, d), off);
                        }
                        vis = seen / 12.0;
                    }
                    VsOut o;
                    o.pos   = float4(_FlareXform.xy + float2(rot.x * _FlareSize.z, rot.y), 0.0, 1.0);
                    o.local = c;
                    o.vis   = vis;
                    return o;
                }

                float Hash1(float n) { return frac(sin(n) * 43758.5453); }

                float Shape(float2 c) {
                    float shape = _FlareShape.x;
                    float soft  = _FlareShape.z;
                    float r     = length(c);
                    if (shape < 0.5) {                                   // Glow
                        return pow(saturate(1.0 - r), 1.5 + soft * 4.5);
                    }
                    if (shape < 1.5) {                                   // Ring
                        float w = _FlareShape.w;
                        float d = abs(r - (1.0 - w)) / w;
                        return pow(saturate(1.0 - d), 1.0 + soft * 3.0);
                    }
                    if (shape < 2.5) {                                   // Polygon
                        float n      = _FlareShape.y;
                        float sector = 6.2831853 / n;
                        float a      = atan2(c.y, c.x) + 12.5663706;
                        float e      = r * cos(fmod(a, sector) - sector * 0.5) / cos(sector * 0.5);
                        float inside = 1.0 - smoothstep(1.0 - soft * 0.5 - 0.02, 1.0, e);
                        return inside * (0.3 + 0.7 * e * e);
                    }
                    if (shape < 3.5) {                                   // Streak
                        float x = abs(c.x), y = abs(c.y);
                        return pow(saturate(1.0 - x), 2.0) * exp(-y * y * 6.0) * saturate(1.0 - y);
                    }
                    // Starburst: лучи разной длины + мягкое ядро.
                    float rays   = _FlareExtra.x;
                    float a01    = atan2(c.y, c.x) / 6.2831853 + 0.5;
                    float idx    = floor(a01 * rays);
                    float len    = 0.35 + 0.65 * Hash1(idx * 7.13 + 1.7);
                    float across = abs(frac(a01 * rays) - 0.5) * 2.0;
                    float thin   = exp(-across * across * 30.0);
                    return pow(saturate(1.0 - r / len), 1.5) * thin + pow(saturate(1.0 - r), 6.0) * 0.5;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float  ch  = _FlareExtra.y;
                    float3 col = ch > 0.0
                               ? float3(Shape(i.local * (1.0 - ch)), Shape(i.local), Shape(i.local * (1.0 + ch)))
                               : float3(1.0, 1.0, 1.0) * Shape(i.local);
                    return float4(col * _FlareColor.rgb * i.vis, 1.0);
                }
            }
        }
    }
}
