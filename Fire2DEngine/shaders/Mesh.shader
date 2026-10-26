// Mesh - встроенный шейдер для одиночного (НЕ-instanced) MeshRenderer'а.
//
// Vertex input - стандартный Vertex (pos:Vec3, uv:Vec2, color:Color). VS
// умножает позицию на u_Model (per-draw MODEL matrix, который MeshRenderer
// ставит из transform объекта) затем на u_ViewProj - настоящая world-space
// геометрия через реальную камеру (Unity MeshRenderer-parity).
//
// Контраст со Standard.shader: тот для GPU instancing (u_InstanceModels[id] из
// DrawMeshInstanced). Здесь - один меш, один transform, u_Model.
//
// Fragment: texture * vertex.color * _Tint. _MainTex по умолчанию "white".
// Render state - opaque 3D (ZTest LEqual, ZWrite On, Cull Back).

shader "Mesh" {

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
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    // u_Model - per-draw MODEL (EngineConstants b0); MeshRenderer
                    // ставит TRS объекта. identity для прочих draw'ов.
                    float4 worldPos = mul(u_Model, float4(i.pos, 1.0));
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
