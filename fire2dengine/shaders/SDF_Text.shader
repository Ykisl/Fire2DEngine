// SDF-text шейдер для UI Canvas.
//
// Атлас содержит signed distance field (SDF) глифов: для каждого пикселя
// его яркость = нормализованное расстояние до ближайшего края глифа,
// `onedge_value` = 0.5 - сама кромка. По мере удаления внутрь глифа значение
// растёт к 1.0, наружу - падает к 0.0.
//
// Чтобы получить чёткий край при ЛЮБОМ масштабе, используем fwidth(d) -
// производную distance по экранным пикселям. Это TMP-эквивалент Anti-Aliased
// SDF.

shader "SDF_Text" {
    properties {
        _MainTex ("SDF Atlas",  2D)              = "white"
        _Tint    ("Tint Color", Color)           = (1, 1, 1, 1)
        _Smooth  ("Smoothness", Range(0, 0.5))   = 0.0
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha, One OneMinusSrcAlpha
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float2 pos    : POSITION;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                    float  weight : TEXCOORD1; // bold offset для SDF-порога
                };

                struct VsOut {
                    float4 pos    : SV_POSITION;
                    float2 uv     : TEXCOORD0;
                    float4 color  : COLOR;
                    float  weight : TEXCOORD1;
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos    = mul(u_ViewProj, float4(i.pos, 0, 1));
                    o.uv     = i.uv;
                    o.color  = i.color;
                    o.weight = i.weight;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    // Distance в alpha-канале (Fontc раскладывает SDF в .a).
                    float d = _MainTex.Sample(_MainTex_sampler, i.uv).a;

                    // Ширина AA-перехода в SDF-units. fwidth ≈ длина градиента
                    // distance по соседним пикселям. Плюс _Smooth для размытия.
                    float w = fwidth(d) + _Smooth;

                    // TMP-style bold: per-vertex weight сдвигает порог.
                    // weight > 0 → порог ниже 0.5 → больше пикселей внутри
                    // глифа → толще.
                    float edge = 0.5 - i.weight;
                    float alpha = smoothstep(edge - w, edge + w, d);

                    return float4(i.color.rgb * _Tint.rgb,
                                  i.color.a   * _Tint.a * alpha);
                }
            }
        }
    }

    fallback "Sprite/Unlit"
}
