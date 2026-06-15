// Per-object refraction/water shader (transparent bucket).
//
// Сэмплит scene-color grab (`_SceneColor` - снимок opaque-прохода ЗА объектом,
// движок биндит его сам, нужно material->SetGrabsSceneColor(true)) с волновым
// смещением UV = рефракция; опционально подмешивает вертикальное planar-
// отражение того же grab'а. Сидит в transparent-бакете (ztest LessEqual, zwrite
// off) - передние OPAQUE-объекты перекрывают воду по depth автоматически.
//
// _SceneColor - GL-копия framebuffer'а (bottom-up); screen-UV выводится из
// clip-pos (тоже bottom-up), поэтому flip НЕ нужен. Если рефракция выглядит
// вертикально-зеркальной на новом backend'е - инвертируй suv.y.
shader "Refraction" {

    properties {
        _MainTex       ("Sprite Mask",            2D)    = "white" {}
        _SceneColor    ("Scene Grab",             2D)    = "black" {}   // engine-driven
        _Tint          ("Water Tint",             Color) = (0.10, 0.42, 0.55, 0.55)
        _RefractAmp    ("Refraction Amplitude",   Float) = 0.03
        _WaveFreq      ("Wave Frequency",         Float) = 6.0
        _WaveSpeed     ("Wave Speed",             Float) = 1.5
        _ReflectAmount ("Reflection Blend 0..1",  Float) = 0.0
        _SurfaceV      ("Reflect Surface V",      Float) = 0.7
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha
            cull   Off
            ztest  LessEqual    // depth-тест против opaque: передний opaque перекрывает воду
            zwrite off          // прозрачная - depth НЕ пишем (painter-sort внутри бакета)

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float3 pos   : POSITION;     // WORLD-позиция (батч строит world-quad'ы)
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                    float4 clip  : TEXCOORD1;    // для вывода screen-UV в FS
                    float2 world : TEXCOORD2;    // world.xy для волновой фазы
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = mul(u_ViewProj, float4(i.pos, 1));
                    o.clip  = o.pos;
                    o.world = i.pos.xy;
                    o.uv    = i.uv;
                    o.color = i.color;
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float  t   = u_Time.y;
                    // Screen-UV из clip-space (perspective-correct через /w). Grab -
                    // bottom-up framebuffer-копия, screen-UV тоже bottom-up - flip не нужен.
                    float2 suv = i.clip.xy / i.clip.w * 0.5 + 0.5;

                    // Волновое смещение по world-позиции + времени.
                    float2 off;
                    off.x = sin(i.world.y * _WaveFreq + t * _WaveSpeed) * _RefractAmp;
                    off.y = cos(i.world.x * _WaveFreq + t * _WaveSpeed) * _RefractAmp;

                    // Рефракция: сцена прямо за водой, со смещением.
                    float3 refr = _SceneColor.Sample(_SceneColor_sampler, suv + off).rgb;

                    // Отражение: сцена, зеркально отражённая по вертикали вокруг
                    // линии поверхности _SurfaceV (ClampToEdge grab'а гасит выход
                    // за [0,1]). Смешивается с рефракцией по _ReflectAmount.
                    float2 ruv  = float2(suv.x + off.x, 2.0 * _SurfaceV - suv.y + off.y);
                    float3 refl = _SceneColor.Sample(_SceneColor_sampler, ruv).rgb;

                    float3 scene = lerp(refr, refl, saturate(_ReflectAmount));

                    // Подмешиваем water-тон по _Tint.a; sprite-маска (alpha) задаёт форму.
                    float  mask = _MainTex.Sample(_MainTex_sampler, i.uv).a;
                    float3 col  = lerp(scene, _Tint.rgb, _Tint.a);
                    return float4(col, i.color.a * mask);
                }
            }
        }
    }
}
