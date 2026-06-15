// Непрозрачный sprite-шейдер для RefractionDemo (reef сзади + камень спереди).
// В ОТЛИЧИЕ от built-in Sprite (transparent, zwrite off) - пишет depth
// (zwrite on, ztest LessEqual) и сидит в Opaque-бакете (material renderQueue
// <2500). Это нужно чтобы: (1) попасть в scene-color grab (за водой -> рефракция),
// (2) передним камнем перекрывать воду ПО DEPTH (water в transparent-бакете
// depth-тестируется против этого depth). texture * vertex.color * _Tint.
shader "OpaqueSprite" {

    properties {
        _MainTex ("Main Texture", 2D)    = "white" {}
        _Tint    ("Tint",         Color) = (1, 1, 1, 1)
    }

    subshader {
        tags { "Queue" = "Geometry" }

        pass {
            cull   Off
            ztest  LessEqual
            zwrite on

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
                    o.pos   = mul(u_ViewProj, float4(i.pos, 1));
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
