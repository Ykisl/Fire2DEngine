// Простой post-processing шейдер: волновое искажение + grayscale + vignette.
//
// Демонстрирует:
//   • Built-in переменные: u_Time, u_Resolution (заполняются автоматически).
//   • multi_compile keyword'ы: WAVE / GRAYSCALE / VIGNETTE (8 вариантов).
//   • #include - выносим color utilities в Color.hlsli, импортим их сюда.

shader "PostFx" {

    properties {
        _MainTex   ("Scene Texture",  2D)            = "white"
        _WaveAmp   ("Wave Amplitude", Range(0, 0.1)) = 0.02
        _WaveFreq  ("Wave Frequency", Range(1, 30))  = 12
    }

    subshader {
        pass {
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ WAVE
                #pragma multi_compile _ GRAYSCALE
                #pragma multi_compile _ VIGNETTE

                // Общие color-утилиты. Файл резолвится относительно .shader.
                #include "Color.hlsli"

                struct VsIn {
                    float3 pos   : POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;     // прокидываем - иначе COLOR-вход вырежется
                                              // и reflected layout не совпадёт с quad
                };

                // Passthrough: fullscreen quad движкового post-стека уже в
                // clip-space NDC (без u_ViewProj). Камера не участвует.
                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = float4(i.pos, 1);
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float2 uv = i.uv;

                    #ifdef WAVE
                        uv.x += sin(TargetToScreenUV(uv).y * _WaveFreq + u_Time.y * 3.0) * _WaveAmp;
                    #endif

                    float4 c = _MainTex.Sample(_MainTex_sampler, uv);

                    #ifdef GRAYSCALE
                        c.rgb = Desaturate(c.rgb);
                    #endif

                    #ifdef VIGNETTE
                        c.rgb *= Vignette(i.uv, 0.4, 1.4);
                    #endif

                    return c;
                }
            }
        }
    }
}
