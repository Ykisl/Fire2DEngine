// Blit - встроенная копия текстуры 1:1 (Unity URP CoreBlit): Graphics::Blit без
// своего материала, копии стека пост-обработки. Полноэкранный квад уже в
// clip-space (NDC -1..1), камера не участвует.

shader "Blit" {

    properties {
        _MainTex ("Source", 2D) = "white" {}
    }

    subshader {
        tags { "Queue" = "Overlay" }

        pass {
            cull   Off
            zwrite off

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
                    o.pos   = float4(i.pos, 1);   // уже clip-space NDC
                    o.uv    = i.uv;
                    o.color = i.color;            // прокидываем, чтобы COLOR-вход не вырезался
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    return _MainTex.Sample(_MainTex_sampler, i.uv);
                }
            }
        }
    }
}
