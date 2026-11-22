// Unlit - встроенный неосвещённый 3D-шейдер (Unity URP Unlit): цвет без света.
//
// Vertex input - VertexLit (pos:Vec3, normal:Vec3, uv:Vec2, color:Color): модели
// .fmesh, Primitives::LitCube/LitSphere/LitPlane/LitQuad, свои VertexLit-меши.
// Позиция в мир - u_Model (MeshRenderer) или u_InstanceModels[id] в варианте
// INSTANCING_ON (его включает Graphics::DrawMeshInstanced сам) - один материал на оба.
//
// Цвет = _MainTex * vertex color * _Tint. Свет и тени не принимает; отбрасывает
// тень и попадает в экранный AO встроенными проходами движка (VertexLit).
// ALPHA_TEST - отбрасывание по alpha < _Cutoff.
// Render state - opaque (ZTest LEqual, ZWrite On, Cull Back).

shader "Unlit" {

    properties {
        _MainTex ("Base Map",     2D)          = "white"
        _Tint    ("Base Color",   Color)       = (1, 1, 1, 1)
        _Cutoff  ("Alpha Cutoff", Range(0, 1)) = 0.5
    }

    subshader {
        tags { "Queue" = "Geometry" }

        pass {
            cull   Back
            ztest  LessEqual
            zwrite on

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ INSTANCING_ON
                #pragma multi_compile _ ALPHA_TEST

                struct VsIn {
                    float3 pos    : POSITION;
                    float3 normal : NORMAL;     // раскладка VertexLit (свет не нужен)
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                    uint   iid    : SV_InstanceID;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                VsOut vert(VsIn i) {
                #ifdef INSTANCING_ON
                    float4x4 model = u_InstanceModels[i.iid];
                #else
                    float4x4 model = u_Model;
                #endif
                    VsOut o;
                    o.pos   = mul(u_ViewProj, mul(model, float4(i.pos, 1.0)));
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                #ifdef ALPHA_TEST
                    clip(c.a - _Cutoff);
                #endif
                    return c;
                }
            }
        }
    }
}
