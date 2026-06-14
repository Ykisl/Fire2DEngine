// Демо multi-pass: outline + sprite.
//
//   Pass 1 (outline): растягивает quad на _OutlineWidth, рисует _OutlineColor.
//                     (всё кроме alpha=0 пикселей текстуры - для контура.)
//   Pass 2 (main):    обычный sprite с тинтом.
//
// Поскольку первый pass рисуется первым, он окажется СЗАДИ второго (без
// depth-теста просто перекрывается). Получаем эффект «контура за спрайтом».

shader "Outline" {

    properties {
        _MainTex       ("Main Texture",   2D)            = "white"
        _Tint          ("Tint",           Color)         = (1, 1, 1, 1)
        _OutlineColor  ("Outline Color",  Color)         = (0, 0, 0, 1)
        _OutlineWidth  ("Outline Width",  Range(1, 1.5)) = 1.1
    }

    subshader {
        tags { "Queue" = "Transparent" }

        // ---- Pass 1: outline -----------------------------------------------
        pass {
            blend  SrcAlpha OneMinusSrcAlpha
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
                    float4 pos : SV_POSITION;
                    float2 uv  : TEXCOORD0;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    // Раздуваем quad от центра. Простейший outline для 2D -
                    // работает если меш центрирован в (0,0).
                    o.pos = mul(u_ViewProj, float4(i.pos * _OutlineWidth, 0, 1));
                    o.uv  = i.uv;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    // Контур только там, где текстура непрозрачная.
                    float a = _MainTex.Sample(_MainTex_sampler, i.uv).a;
                    return float4(_OutlineColor.rgb, _OutlineColor.a * a);
                }
            }
        }

        // ---- Pass 2: основной спрайт ---------------------------------------
        pass {
            blend  SrcAlpha OneMinusSrcAlpha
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
                    o.pos   = mul(u_ViewProj, float4(i.pos, 0, 1));
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    return _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;
                }
            }
        }
    }
}
