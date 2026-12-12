// LineBatch / Debug-overlay / ShapeRenderer shader.
// final = i.color * _Tint * sample(_MainTex, uv)
//
// _MainTex default = "white" (1x1 неизменное) - для color-only lines (Debug
// overlay, обычные ShapeRenderer-обводки) даёт identity-проход. Для rope /
// wire / неоновых эффектов: Stroke.texture → material->SetTexture("_MainTex").
// UV.U идёт вдоль линии, V - поперёк (0=одна сторона, 1=другая); tileLength
// контролирует repeat вдоль длины.

shader "Line" {

    properties {
        _Tint    ("Tint",         Color) = (1, 1, 1, 1)
        _MainTex ("Main Texture", 2D)    = "white" {}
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
                    float4 tex = _MainTex.Sample(_MainTex_sampler, i.uv);
                    return i.color * _Tint * tex;
                }
            }
        }
    }
}
