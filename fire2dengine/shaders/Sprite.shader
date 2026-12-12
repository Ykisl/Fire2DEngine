// Стандартный спрайтовый шейдер: текстура * vertex-color * tint.
// Опционально alpha-test через ALPHA_TEST keyword.
//
// Пользователь пишет обычный HLSL без cbuffer/register - Fire2DShaderc
// автоматически оборачивает:
//   • built-ins (u_ViewProj, u_Time, ...) - в cbuffer EngineConstants
//   • properties (_Tint, _Cutoff)         - в cbuffer MaterialConstants
//   • Texture2D-properties (_MainTex)     - отдельные SRV + SamplerState
// слоты (b0/b1/t0/s0/...) тоже расставляются компилятором.

shader "Sprite" {

    properties {
        _MainTex ("Main Texture", 2D)            = "white"
        _Tint    ("Tint Color",   Color)         = (1, 1, 1, 1)
        _Cutoff  ("Alpha Cutoff", Range(0, 1))   = 0.1
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha, One OneMinusSrcAlpha
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ ALPHA_TEST

                struct VsIn {
                    float3 pos   : POSITION;     // Vertex - Unity-like 3D pipeline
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
                    o.pos   = mul(u_ViewProj, float4(i.pos, 1));
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                    #ifdef ALPHA_TEST
                        if (c.a < _Cutoff) discard;
                    #endif
                    return c;
                }
            }
        }
    }

    fallback "Sprite/Unlit"
}
