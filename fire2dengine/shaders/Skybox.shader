shader "Skybox/Panoramic" {
    properties {
        _MainTex ("Panorama", 2D) = "white"
        _Tint ("Tint", Color) = (1,1,1,1)
        _Exposure ("Exposure (EV)", Range(-12,12)) = 0
        _Rotation ("Rotation (deg)", Range(-360,360)) = 0
        _RayX ("RayX", Vector) = (1,1,1,1)
        _RayY ("RayY", Vector) = (1,1,1,1)
        _RayZ ("RayZ", Vector) = (1,1,1,1)
        _OutputParams ("OutputParams", Vector) = (1,1,1,1)
    }

    subshader {
        pass {
            cull Off
            zwrite off
            hlslprogram {
                #pragma vertex vert
                #pragma fragment frag

                struct Input {
                    float3 pos : POSITION;
                    float2 uv : TEXCOORD0;
                    float4 color : COLOR;
                };
                struct Varyings {
                    float4 pos : SV_POSITION;
                    float2 uv : TEXCOORD0;
                };
                Varyings vert(Input v) {
                    Varyings o;
                    o.pos = float4(v.pos.xy,0.99999,1);
                    o.uv = v.pos.xy;
                    return o;
                }
                float4 frag(Varyings i) : SV_TARGET {
                    float3 dir = normalize(_RayZ.xyz+i.uv.x*_RayX.xyz+i.uv.y*_RayY.xyz);
                    float azimuth = abs(dir.x)+abs(dir.z)<1e-6 ? 0.0 : atan2(dir.x,-dir.z);
                    float2 uv = float2(frac(0.5+azimuth*0.159154943+_Rotation/360.0),
                        0.5+_OutputParams.y*asin(clamp(dir.y,-1.0,1.0))*0.318309886);
                    // Continuous derivatives across the longitude seam.
                    float2 dx = ddx(uv), dy = ddy(uv);
                    dx.x -= round(dx.x);
                    dy.x -= round(dy.x);
                    float3 rgb = max(0.0, _MainTex.SampleGrad(_MainTex_sampler,uv,dx,dy).rgb
                        * _Tint.rgb * exp2(clamp(_Exposure,-12.0,12.0)));
                    if (_OutputParams.z > 0.5) rgb /= 1.0+rgb;
                    if (_OutputParams.w > 0.5) rgb = pow(rgb,1.0/2.2);
                    return float4(rgb,1);
                }
            }
        }
    }
}
