// Фикстура RenderTests ShaderPasses: свои pass'ы LightMode и своя модель света.
//   Forward      - FragmentLit + #pragma lighting Flat (половина цвета источника,
//                  без нормали и бликов) - проверка общего входа и своей модели;
//   ShadowCaster - свой отбрасыватель; NO_SHADOW (только у этого pass'а) - тени нет;
//   DepthNormals - свой проход глубины-нормалей; NO_DEPTH_NORMALS - объекта в нём нет.
// У pass'ов разные multi_compile - проверка раскладки keyword'ов по pass'ам.

shader "CustomPasses" {

    properties {
        _Tint ("Base Color", Color) = (1, 1, 1, 1)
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
                #pragma lighting Flat

                struct VsIn {
                    float3 pos    : POSITION;
                    float3 normal : NORMAL;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                };
                struct VsOut {
                    float4 pos        : SV_POSITION;
                    float3 positionWS : TEXCOORD0;
                    float3 normalWS   : TEXCOORD1;
                };

                VsOut vert(VsIn i) {
                    float4 positionWS = mul(u_Model, float4(i.pos, 1.0));
                    VsOut o;
                    o.pos        = mul(u_ViewProj, positionWS);
                    o.positionWS = positionWS.xyz;
                    o.normalWS   = ObjectToWorldNormal(u_Model, i.normal);
                    return o;
                }

                float3 LightingFlat(SurfaceData s, Light light, InputData input) {
                    return s.albedo * light.color * 0.5;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    SurfaceData s = InitializeSurfaceData();
                    s.albedo = _Tint.rgb;
                    return FragmentLit(InitializeInputData(i.positionWS, i.normalWS, i.pos), s);
                }
            }
        }

        pass {
            tags { "LightMode" = "ShadowCaster" }
            cull   Back
            ztest  LessEqual
            zwrite on

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ NO_SHADOW

                struct VsIn {
                    float3 pos    : POSITION;
                    float3 normal : NORMAL;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                };
                struct VsOut { float4 pos : SV_POSITION; };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos = ShadowCasterPositionCS(mul(u_Model, float4(i.pos, 1.0)).xyz,
                                                   ObjectToWorldNormal(u_Model, i.normal));
                    return o;
                }

                void frag(VsOut i) {
                #ifdef NO_SHADOW
                    clip(-1.0);
                #endif
                }
            }
        }

        pass {
            tags { "LightMode" = "DepthNormals" }
            cull   Back
            ztest  LessEqual
            zwrite on

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ NO_DEPTH_NORMALS

                struct VsIn {
                    float3 pos    : POSITION;
                    float3 normal : NORMAL;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                };
                struct VsOut {
                    float4 pos        : SV_POSITION;
                    float3 positionWS : TEXCOORD0;
                    float3 normalWS   : TEXCOORD1;
                };

                VsOut vert(VsIn i) {
                    float4 positionWS = mul(u_Model, float4(i.pos, 1.0));
                    VsOut o;
                    o.pos        = mul(u_ViewProj, positionWS);
                    o.positionWS = positionWS.xyz;
                    o.normalWS   = ObjectToWorldNormal(u_Model, i.normal);
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                #ifdef NO_DEPTH_NORMALS
                    clip(-1.0);
                #endif
                    return EncodeDepthNormals(i.normalWS, i.positionWS);
                }
            }
        }
    }
}
