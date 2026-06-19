// DepthFade - soft intersection / force-field через `_CameraDepthTexture`.
//
// Демонстрирует Unity-style depth texture: прозрачный спрайт сэмплит глубину
// НЕПРОЗРАЧНОЙ сцены (opaque-depth, снятый движком после Pass1 в
// `_CameraDepthTexture`) и подсвечивает кромку там, где приближается к
// геометрии (классический soft-particle / force-field эффект).
//
// Контракт:
//   - `_CameraDepthTexture` - engine-driven (движок биндит сам, когда у камеры
//     depthTextureMode = Depth). Дефолт "white" = far (depth 1.0).
//   - LinearEyeDepth(d) инжектится Fire2DShaderc'ом (виден по ссылке на имя):
//     window-depth [0,1] -> eye-space дистанция (из u_NearFarFovAspect).
//   - screen-UV из clip-pos (тот же приём, что _SceneColor в Refraction.shader -
//     grab bottom-up, screen-UV тоже bottom-up, flip не нужен).
//   - SV_Position.z в FS = собственная window-глубина фрагмента.

shader "DepthFade" {

    properties {
        _MainTex            ("Sprite",                2D)    = "white"
        _CameraDepthTexture ("Camera Depth",          2D)    = "white" {}   // engine-driven
        _Tint               ("Body Tint",             Color) = (0.20, 0.55, 0.95, 0.22)
        _EdgeColor          ("Intersection Glow",     Color) = (0.65, 0.92, 1.0, 1.0)
        _EdgeWidth          ("Edge Width (world u)",  Float) = 0.7
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha
            cull   Off
            ztest  LessEqual    // передний opaque перекрывает поле (как обычная вода)
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float3 pos   : POSITION;     // WORLD-позиция (батч строит world-quad)
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                    float4 clip  : TEXCOORD1;    // для screen-UV в FS
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = mul(u_ViewProj, float4(i.pos, 1));
                    o.clip  = o.pos;
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    // Screen-UV из clip-space (perspective-correct /w). Depth-grab -
                    // bottom-up framebuffer-копия, screen-UV тоже bottom-up - flip не нужен.
                    float2 suv = i.clip.xy / i.clip.w * 0.5 + 0.5;

                    // Глубина НЕПРОЗРАЧНОЙ сцены за этим фрагментом (raw -> eye-дистанция).
                    float sceneRaw = _CameraDepthTexture.Sample(_CameraDepthTexture_sampler, suv).r;
                    float sceneEye = LinearEyeDepth(sceneRaw);

                    // Собственная eye-глубина фрагмента (SV_Position.z = window-depth [0,1]).
                    float ownEye = LinearEyeDepth(i.pos.z);

                    // Близость к пересечению с геометрией -> кромочный glow.
                    // diff > 0: opaque-поверхность ДАЛЬШЕ фрагмента (поле перед ней);
                    // diff -> 0: фрагмент почти касается геометрии -> яркая кромка.
                    float diff = sceneEye - ownEye;
                    float edge = 1.0 - saturate(diff / max(_EdgeWidth, 1e-4));

                    float4 body = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                    float3 rgb  = lerp(body.rgb, _EdgeColor.rgb, edge);
                    float  a    = saturate(body.a + edge * edge * _EdgeColor.a);
                    return float4(rgb, a);
                }
            }
        }
    }
}
