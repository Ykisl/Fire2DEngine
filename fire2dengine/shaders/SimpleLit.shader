// SimpleLit - встроенный освещаемый шейдер для 3D-мешей (модели .fmesh,
// Primitives::LitCube/LitSphere/LitPlane, свои VertexLit-меши).
//
// Vertex input - VertexLit (pos:Vec3, normal:Vec3, uv:Vec2, color:Color).
// Позиция в мир - u_Model (MeshRenderer) или u_InstanceModels[id] в варианте
// INSTANCING_ON (его включает Graphics::DrawMeshInstanced сам).
//
// Освещение (forward, Light-компоненты + Scene::renderSettings.ambient):
//   albedo   = _MainTex * vertex color * _Tint
//   diffuse  = albedo * (1 - metallic) * (ambient + sum Lambert)
//   specular = F0 * нормированный Blinn-Phong, F0 = lerp(0.08 * _Specular,
//              albedo, _Metallic) - metallic/smoothness как у Unity Standard,
//              _Specular 0.5 = F0 4% (конвенция Blender)
//   + _EmissionColor
// Тени - shadowAttenuation источника (карта теней направленного света,
// Render::ShadowPass); отбрасывает такой материал - встроенный ShadowCaster.
// Экранный AO (override AmbientOcclusion объёмов) - GetAmbientOcclusion: indirect гасит
// ambient, direct - свет источников; эмиссия не затеняется.
// ALPHA_TEST - отбрасывание по alpha < _Cutoff (листва, решётки).
// Render state - opaque (ZTest LEqual, ZWrite On, Cull Back).

shader "SimpleLit" {

    properties {
        _MainTex       ("Base Map",       2D)           = "white"
        _Tint          ("Base Color",     Color)        = (1, 1, 1, 1)
        _Metallic      ("Metallic",       Range(0, 1))  = 0
        _Smoothness    ("Smoothness",     Range(0, 1))  = 0.5
        _Specular      ("Specular",       Range(0, 1))  = 0.5
        _EmissionColor ("Emission",       Color)        = (0, 0, 0, 1)
        _Cutoff        ("Alpha Cutoff",   Range(0, 1))  = 0.5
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
                    float3 normal : NORMAL;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                    uint   iid    : SV_InstanceID;
                };

                struct VsOut {
                    float4 pos        : SV_POSITION;
                    float2 uv         : TEXCOORD0;
                    float3 positionWS : TEXCOORD1;
                    float3 normalWS   : TEXCOORD2;
                    float4 color      : COLOR;
                };

                VsOut vert(VsIn i) {
                #ifdef INSTANCING_ON
                    float4x4 model = u_InstanceModels[i.iid];
                #else
                    float4x4 model = u_Model;
                #endif
                    float4 positionWS = mul(model, float4(i.pos, 1.0));
                    VsOut o;
                    o.pos        = mul(u_ViewProj, positionWS);
                    o.uv         = i.uv;
                    o.positionWS = positionWS.xyz;
                    o.normalWS   = ObjectToWorldNormal(model, i.normal);
                    o.color      = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 albedo = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                #ifdef ALPHA_TEST
                    clip(albedo.a - _Cutoff);
                #endif
                    float3 n = normalize(i.normalWS);
                    float3 v = GetWorldSpaceViewDir(i.positionWS);

                    AmbientOcclusion ao = GetAmbientOcclusion(i.pos);
                    float3 f0      = lerp((0.08 * _Specular).xxx, albedo.rgb, _Metallic);
                    float3 diffuse = SampleAmbient(n) * ao.indirect;
                    float3 spec    = float3(0.0, 0.0, 0.0);
                    int count = GetLightCount();
                    for (int li = 0; li < count; ++li) {
                        if (!LightInRange(li, i.positionWS)) continue;   // вне range / конуса - мимо
                        Light l = GetLight(li, i.positionWS);
                        float3 radiance = l.color * l.distanceAttenuation * l.shadowAttenuation * ao.direct;
                        diffuse += LightingLambert(radiance, l.direction, n);
                        spec    += LightingSpecular(radiance, l.direction, n, v, f0, _Smoothness);
                    }
                    float3 color = albedo.rgb * (1.0 - _Metallic) * diffuse + spec + _EmissionColor.rgb;
                    return float4(color, albedo.a);
                }
            }
        }
    }
}
