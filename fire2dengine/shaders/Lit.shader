// Lit - встроенный PBR-шейдер (Unity URP Lit, metallic workflow) для 3D-мешей:
// модели .fmesh с PBR-материалами (glTF, PBR FBX - Assets::LoadModel ставит его
// сам), Primitives::Lit*, свои VertexLit-меши.
//
// Vertex input - VertexLit (pos:Vec3, normal:Vec3, uv:Vec2, color:Color, tangent:Vec4).
// Позиция в мир - u_Model (MeshRenderer) или u_InstanceModels[id] в варианте
// INSTANCING_ON (его включает Graphics::DrawMeshInstanced сам).
//
// Поверхность (раскладка карт - glTF, все по первому UV):
//   albedo     = _MainTex * vertex color * _Tint
//   metallic   = _Metallic * _MetallicRoughnessMap.b
//   smoothness = 1 - (1 - _Smoothness) * _MetallicRoughnessMap.g   (glTF: roughness = factor * G)
//   occlusion  = lerp(1, _OcclusionMap.r, _OcclusionStrength)       (только окружающий свет)
//   emission   = _EmissionColor * _EmissionMap
//   нормаль    = _BumpMap (_NORMALMAP; пространство касательных, +Y - вверх по картинке,
//                как glTF / Blender), наклон * _BumpScale; тангенты - MikkTSpace
// Упакованная ORM-текстура (R occlusion, G roughness, B metallic) идёт и в
// _MetallicRoughnessMap, и в _OcclusionMap. Карты без назначения - белые.
// Свет - FragmentLit с моделью LightingPBR (GGX, как URP Lit): источники с
// тенями, ambient и отражение окружения с экранным AO и AO материала, эмиссия.
// Отбрасывает тень и пишет глубину-нормали встроенными проходами движка.
// ALPHA_TEST - отбрасывание по alpha < _Cutoff. Opaque (ZTest LEqual, ZWrite On, Cull Back).

shader "Lit" {

    properties {
        _MainTex              ("Base Map",               2D)          = "white"
        _Tint                 ("Base Color",             Color)       = (1, 1, 1, 1)
        _Metallic             ("Metallic",               Range(0, 1)) = 0
        _Smoothness           ("Smoothness",             Range(0, 1)) = 0.5
        _MetallicRoughnessMap ("Metallic Roughness Map", 2D)          = "white"
        _OcclusionMap         ("Occlusion Map",          2D)          = "white"
        _OcclusionStrength    ("Occlusion Strength",     Range(0, 1)) = 1
        _EmissionMap          ("Emission Map",           2D)          = "white"
        _EmissionColor        ("Emission",               Color)       = (0, 0, 0, 1)
        _BumpMap              ("Normal Map",             2D)          = "bump"
        _BumpScale            ("Normal Scale",           Float)       = 1
        _Cutoff               ("Alpha Cutoff",           Range(0, 1)) = 0.5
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
                #pragma lighting PBR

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
                    float4 mr        = _MetallicRoughnessMap.Sample(_MetallicRoughnessMap_sampler, i.uv);
                    float  occlusion = _OcclusionMap.Sample(_OcclusionMap_sampler, i.uv).r;
                    SurfaceData s = InitializeSurfaceData();
                    s.albedo     = albedo.rgb;
                    s.alpha      = albedo.a;
                    s.metallic   = _Metallic * mr.b;
                    s.smoothness = 1.0 - (1.0 - _Smoothness) * mr.g;
                    s.occlusion  = lerp(1.0, occlusion, _OcclusionStrength);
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
