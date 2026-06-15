// MaskResolve - резолв post-fx occluder stencil -> R8 mask.
//
// Движковый built-in (как LinearPresent). Рисуется fullscreen-квадом в R8
// mask-RT, чей FBO делит depth/stencil renderbuffer со scene-RT. Резолв
// активируется per-draw stencil-TEST override'ом (OccluderStencilTest:
// compare=Equal, ref=1, readMask=0x01, writeMask=0) - поэтому фрагменты
// проходят ТОЛЬКО там, где scene-проход записал occluder-бит. Там пишем 1,
// иначе stencil-test отбраковывает фрагмент и остаётся очищенный 0.
//
// Никакого stencil-синтаксиса в самом шейдере - тест ставит движок снаружи
// (единственная stencil-операция, доступная post-side на GLES3/WebGL2).
//
// Fullscreen quad уже в clip-space NDC - позиции в SV_POSITION напрямую, без
// u_ViewProj. depth-test по умолчанию OFF (DepthState.testEnabled=false), так
// что значения depth сцены в общем буфере резолв НЕ отбраковывают.

shader "MaskResolve" {

    subshader {
        pass {
            // Нет blend → opaque 1:1 store. cull/zwrite off - fullscreen.
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float2 pos   : POSITION;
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
                    o.pos   = float4(i.pos, 0, 1);   // уже clip-space NDC
                    o.uv    = i.uv;
                    o.color = i.color;               // прокидываем (иначе COLOR-вход вырежется)
                    return o;
                }

                // R8-таргет: пишется только .r. 1 = occluder (post-эффект пропустит).
                float4 frag(VsOut i) : SV_TARGET {
                    return float4(1.0, 0.0, 0.0, 1.0);
                }
            }
        }
    }
}
