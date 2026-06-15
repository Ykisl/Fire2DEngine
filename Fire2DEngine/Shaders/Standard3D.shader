// Standard3D - встроенный шейдер для GPU instancing (Phase 2).
//
// Vertex input - стандартный Vertex3D (pos:Vec3, uv:Vec2, color:Color). VS
// читает SV_InstanceID, выбирает u_InstanceModels[id] из InstanceConstants
// cbuffer (HlslInjector авто-инжектит при ссылке на InstanceConstants /
// u_InstanceModels), применяет model * pos * u_ViewProj.
//
// Fragment: texture * vertex.color * _Tint. _MainTex по умолчанию "white"
// (тинт-only, как Triangle.shader); если задана, текстура per-face UV (см.
// Primitives::Cube3D).
//
// Render queue / state - opaque 3D (ZTest LEqual, ZWrite On). Подходит для
// батча непрозрачных 3D-объектов; для transparency используй кастомный
// материал с blend.

shader "Standard3D" {

    properties {
        _MainTex ("Main Texture", 2D)    = "white"
        _Tint    ("Tint Color",   Color) = (1, 1, 1, 1)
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

                struct VsIn {
                    float3 pos   : POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                    uint   iid   : SV_InstanceID;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    // Reading u_InstanceModels[iid] triggers HlslInjector
                    // to inject cbuffer InstanceConstants : register(b2).
                    float4x4 model = u_InstanceModels[i.iid];
                    float4 worldPos = mul(model, float4(i.pos, 1.0));
                    o.pos   = mul(u_ViewProj, worldPos);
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
