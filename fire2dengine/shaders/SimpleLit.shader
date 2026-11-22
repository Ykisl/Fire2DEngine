// SimpleLit - встроенный освещаемый шейдер для 3D-мешей (модели .fmesh,
// Primitives::LitCube/LitSphere/LitPlane, свои VertexLit-меши).
//
// Vertex input - VertexLit (pos:Vec3, normal:Vec3, uv:Vec2, color:Color, tangent:Vec4).
// Позиция в мир - u_Model (MeshRenderer) или u_InstanceModels[id] в варианте
// INSTANCING_ON (его включает Graphics::DrawMeshInstanced сам).
//
// Освещение (forward, Light-компоненты + Scene::renderSettings.ambient):
//   albedo   = _MainTex * vertex color * _Tint
//   diffuse  = albedo * (1 - metallic) * (ambient + sum Lambert)
//   specular = F0 * нормированный Blinn-Phong, F0 = lerp(0.08 * _Specular,
//              albedo, _Metallic) - metallic/smoothness как у Unity Standard,
//              _Specular 0.5 = F0 4% (конвенция Blender)
//   + _EmissionColor * _EmissionMap (URP Simple Lit; карта без назначения - белая)
//   нормаль - _BumpMap (_NORMALMAP; касательные, +Y - вверх по картинке) * _BumpScale
// Свет - общий вход движка FragmentLit (SurfaceData / InputData, модель
// LightingStandard): ambient с экранным AO, источники с тенями, эмиссия.
// Отбрасывает тень и пишет глубину-нормали встроенными проходами движка.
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
        _EmissionMap   ("Emission Map",   2D)           = "white"
        _BumpMap       ("Normal Map",     2D)           = "bump"
        _BumpScale     ("Normal Scale",   Float)        = 1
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
                #pragma multi_compile _ _NORMALMAP

                struct VsIn {
                    float3 pos     : POSITION;
                    float3 normal  : NORMAL;
                    float2 uv      : TEXCOORD0;
                    float4 color   : COLOR;
                    float4 tangent : TANGENT;
                    uint   iid     : SV_InstanceID;
                };

                struct VsOut {
                    float4 pos        : SV_POSITION;
                    float2 uv         : TEXCOORD0;
                    float3 positionWS : TEXCOORD1;
                    float3 normalWS   : TEXCOORD2;
                #ifdef _NORMALMAP
                    float4 tangentWS  : TEXCOORD3;   // w - знак битангента
                #endif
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
                #ifdef _NORMALMAP
                    o.tangentWS  = ObjectToWorldTangent(model, i.tangent);
                #endif
                    o.color      = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 albedo = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                #ifdef ALPHA_TEST
                    clip(albedo.a - _Cutoff);
                #endif
                    SurfaceData s = InitializeSurfaceData();
                    s.albedo     = albedo.rgb;
                    s.alpha      = albedo.a;
                    s.metallic   = _Metallic;
                    s.smoothness = _Smoothness;
                    s.specular   = _Specular;
                    s.emission   = _EmissionColor.rgb * _EmissionMap.Sample(_EmissionMap_sampler, i.uv).rgb;
                    float3 normalWS = i.normalWS;
                #ifdef _NORMALMAP
                    // Как в MikkTSpace: базис из интерполированных N и T, без нормировки до перевода.
                    float3 normalTS = UnpackNormalScale(_BumpMap.Sample(_BumpMap_sampler, i.uv), _BumpScale);
                    normalWS = TransformTangentToWorld(normalTS,
                        CreateTangentToWorld(i.normalWS, i.tangentWS.xyz, i.tangentWS.w));
                #endif
                    return FragmentLit(InitializeInputData(i.positionWS, normalWS, i.pos), s);
                }
            }
        }
    }
}
