// Шейдер LineBatch / Debug-overlay'я: цвет = vertex color * tint.
// Текстура не используется (UV пропускается), но vertex layout совпадает с
// общим StandardVertex2DLayout — поэтому atrib a_UV объявлен в HLSL pro
// форма.

shader "Line" {

    properties {
        _Tint ("Tint", Color) = (1, 1, 1, 1)
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float2 pos   : POSITION;
                    float2 uv    : TEXCOORD0;   // ignored, но в layout есть
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float4 color : COLOR;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = mul(u_ViewProj, float4(i.pos, 0, 1));
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    return i.color * _Tint;
                }
            }
        }
    }
}
