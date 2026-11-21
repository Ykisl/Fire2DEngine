// HalfBits - тест-фикстура TextureCompression (не движковый built-in): читает
// текстуру в центре текселя и пишет биты half двух каналов побайтно в RGBA8
// (float-цели не читаются обратно) - сверка распаковки BC6H с GPU до бита.
//   _Pair 0 - каналы R, G; 1 - B (и ноль).

shader "HalfBits" {

    properties {
        _MainTex ("Source", 2D)            = "black" {}
        _Pair    ("Channel pair", Float)   = 0
    }

    subshader {
        pass {
            cull   Off
            ztest  Always
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos = float4(i.pos, 1.0);
                    o.uv  = i.uv;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv);
                    float2 v = _Pair < 0.5 ? c.rg : float2(c.b, 0.0);
                    uint a = f32tof16(v.x);
                    uint b = f32tof16(v.y);
                    return float4(float(a & 255u), float(a >> 8), float(b & 255u), float(b >> 8)) / 255.0;
                }
            }
        }
    }
}
