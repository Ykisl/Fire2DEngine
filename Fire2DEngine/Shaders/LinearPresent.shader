// Linear-пайплайн present-pass: блит scene-RT в backbuffer, опционально
// кодируя sRGB OETF (linear->sRGB на store), когда backbuffer НЕ кодирует
// аппаратно (GLES3/WebGL2 = true → нужен; будущий _SRGB swapchain = false).
//
// Fullscreen quad уже в clip-space (NDC -1..1) — позиции передаются в
// SV_POSITION напрямую, БЕЗ u_ViewProj (камера тут не участвует).
//
// _ApplyOETF: >0.5 = кодировать в шейдере (дефолт GLES3); <=0.5 = passthrough
//             (когда swapchain кодирует на store сам).
//
// Это движковый built-in (как Sprite/Line/SDF_Text): HLSL → Fire2DShaderc →
// мульти-таргет .fgs (EMBED kShader_LinearPresent). Никакого backend-
// специфичного GLSL в C++ — present-pass портируется на Vulkan/D3D/Metal
// автоматически.

shader "LinearPresent" {

    properties {
        _MainTex   ("Scene Texture",   2D)    = "white" {}
        _ApplyOETF ("Apply sRGB OETF", Float) = 1.0
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            // Нет строки blend → opaque (1:1 копия). cull/zwrite off — fullscreen.
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float2 pos   : POSITION;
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
                    o.pos   = float4(i.pos, 0, 1);   // уже clip-space NDC
                    o.uv    = i.uv;
                    o.color = i.color;               // прокидываем, чтобы COLOR-вход не вырезался
                    return o;
                }

                float3 linToSrgb(float3 c) {
                    float3 lo = c * 12.92;
                    float3 hi = 1.055 * pow(c, float3(1.0/2.4, 1.0/2.4, 1.0/2.4)) - 0.055;
                    return lerp(lo, hi, step(float3(0.0031308, 0.0031308, 0.0031308), c));
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv);
                    if (_ApplyOETF > 0.5) c.rgb = linToSrgb(c.rgb);
                    return c;
                }
            }
        }
    }
}
