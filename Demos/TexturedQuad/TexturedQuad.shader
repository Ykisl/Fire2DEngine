// Демо-шейдер «TexturedQuad»: texture * vertex-color * tint.
//
// Авторинг через обычный HLSL (как движковые Sprite/Line/SDF_Text):
// Fire2DShaderc оборачивает built-ins (u_ViewProj) в cbuffer EngineConstants,
// _MainTex/_Tint — в SRV/MaterialConstants. Встраивается в .exe демки через
// fire2d_add_shader → kShader_TexturedQuad, грузится ParseShaderBinary+FromBinary.

shader "TexturedQuad" {

    properties {
        _MainTex ("Main Texture", 2D)    = "white" {}
        _Tint    ("Tint Color",   Color) = (1, 1, 1, 1)
    }

    subshader {
        tags { "Queue" = "Geometry" }

        pass {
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
                    o.pos   = mul(u_ViewProj, float4(i.pos, 0, 1));
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    return _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                }
            }
        }
    }
}
