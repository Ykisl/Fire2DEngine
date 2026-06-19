// BlendOpTest - тест-фикстура для blend/blendop сериализации (НЕ движковый
// built-in). Кукается реальным Fire2DShaderc в .fgs и встраивается в TestEngine
// (kShader_BlendOpTest); ShaderBinaryTests парсит и проверяет, что blend-op'ы
// и factors доезжают до RHI::RenderState.
//
// Pass 0: одиночный blendop -> один op на color И alpha (fan-out).
// Pass 1: раздельные op'ы (RevSub/Max) + раздельные factors (короткие имена).

shader "BlendOpTest" {

    subshader {
        pass {
            blend   One One
            blendop Min
            cull    Off
            zwrite  off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };

                VsOut vert(VsIn i) {
                    VsOut o; o.pos = float4(i.pos, 1); o.uv = i.uv; o.color = i.color; return o;
                }
                float4 frag(VsOut i) : SV_TARGET { return i.color; }
            }
        }

        pass {
            blend   One OneMinusSrcAlpha, SrcAlpha DstColor
            blendop RevSub, Max
            cull    Off
            zwrite  off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn  { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
                struct VsOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };

                VsOut vert(VsIn i) {
                    VsOut o; o.pos = float4(i.pos, 1); o.uv = i.uv; o.color = i.color; return o;
                }
                float4 frag(VsOut i) : SV_TARGET { return i.color; }
            }
        }
    }
}
