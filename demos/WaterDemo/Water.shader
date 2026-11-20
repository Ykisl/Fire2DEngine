// Water - world-space post-fx. Headline-демо game-level post-processing:
// мапит экранный UV → мир (built-in u_InvViewProj), находит подводные пиксели
// относительно волнистой поверхности, применяет absorption-градиент по глубине,
// каустику и рефракцию (re-sample сцены со смещённым UV). Шейдер целиком
// game-side - движок даёт только стек, fullscreen-blit и u_InvViewProj.
//
// Зоны/параметры воды игра ставит на материал каждый кадр (см. Main.cpp).

shader "Water" {

    properties {
        _MainTex     ("Scene",            2D)    = "white"
        // Post-fx occluder mask (движок биндит автоматически как built-in).
        // r > 0.5 = помеченный draw (передний solid-террейн) -> возвращаем сцену
        // как есть. Дефолт "black" = маски нет -> эффект применяется везде.
        _PostFxMask  ("PostFx Mask",      2D)    = "black"
        _WaterLevel  ("Water Level (Y)",  Float) = 1.0
        _WaveAmp     ("Wave Amplitude",   Float) = 0.18
        _WaveFreq    ("Wave Frequency",   Float) = 1.4
        _WaveSpeed   ("Wave Speed",       Float) = 1.5
        _MaxDepth    ("Max Depth",        Float) = 7.0
        _DeepColor   ("Deep Color",       Color) = (0.02, 0.12, 0.30, 1.0)
        _ShallowColor("Shallow Color",    Color) = (0.10, 0.42, 0.55, 1.0)
        _Caustic     ("Caustic Strength", Float) = 0.22
        _Refract     ("Refraction",       Float) = 0.014
    }

    subshader {
        pass {
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                // Passthrough VS + PostUvToWorld (built-in u_InvViewProj).
                #include "PostFx.hlsli"

                float4 frag(FullscreenVsOut i) : SV_TARGET {
                    // Post-fx occluder: помеченные draw'ы (передний solid-террейн)
                    // исключены из эффекта - возвращаем нетронутую сцену, вода НЕ
                    // красит их "поверх блоков". Маска - R8 (1 = occluder).
                    if (_PostFxMask.Sample(_PostFxMask_sampler, i.uv).r > 0.5) {
                        return _MainTex.Sample(_MainTex_sampler, i.uv);
                    }

                    float  t     = u_Time.y;
                    float2 world = PostUvToWorld(i.uv);

                    // Волнистая поверхность: высота воды в этой колонке мира.
                    float surf = _WaterLevel
                        + sin(world.x * _WaveFreq        + t * _WaveSpeed)        * _WaveAmp
                        + sin(world.x * _WaveFreq * 2.3  - t * _WaveSpeed * 0.7)  * (_WaveAmp * 0.4);

                    // Над водой - сцена как есть (небо, облака, надводные объекты).
                    if (world.y > surf) {
                        return _MainTex.Sample(_MainTex_sampler, i.uv);
                    }

                    // Под водой: глубина под поверхностью.
                    float depth   = surf - world.y;
                    float depth01 = saturate(depth / _MaxDepth);

                    // Рефракция: смещаем UV волнообразно (re-sample сцены).
                    float2 uvOff;
                    uvOff.x = sin(world.y * 7.0 + t * 2.1) * _Refract;
                    uvOff.y = cos(world.x * 7.0 + t * 1.7) * _Refract;
                    float3 scene = _MainTex.Sample(_MainTex_sampler, ScreenToTargetUV(TargetToScreenUV(i.uv) + uvOff)).rgb;   // смещение - в экранных UV

                    // Absorption: тонируем к глубокому цвету с глубиной.
                    float3 water = lerp(_ShallowColor.rgb, _DeepColor.rgb, depth01);
                    float3 col   = lerp(scene, water, saturate(depth01 * 0.85 + 0.15));

                    // Каустика: анимированные светлые полосы, гаснут с глубиной.
                    float c = sin(world.x * 6.0 + t * 1.3) * sin(world.y * 6.0 - t * 1.1);
                    col += saturate(c) * _Caustic * (1.0 - depth01);

                    // Подсветка кромки поверхности.
                    col += smoothstep(0.07, 0.0, depth) * 0.35;

                    return float4(col, 1.0);
                }
            }
        }
    }
}
