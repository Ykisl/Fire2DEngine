// SpriteWave - кастомный материал для SpriteRenderer (Unity SpriteRenderer.material).
//
// Демонстрирует контракт per-sprite custom material:
//   - стандартный sprite vertex-layout (pos/uv/color);
//   - движковые built-in'ы доступны (u_ViewProj, u_Time);
//   - текстура спрайта приходит в _MainTex;
//   - a_Pos (POSITION) = WORLD-позиция (SpriteBatch строит world-space quad'ы) -
//     VS прокидывает её варьингом world, FS сравнивает world.y с волнистой
//     поверхностью (подводный тинт). Тот же приём, что в полноэкранной воде, но
//     на уровне одного спрайта - без post-fx. NB: world-space a_Pos валиден на
//     2D fast-path (pitch==yaw==0); с pseudo-3D (pitch/yaw) a_Pos спроецирован.
//   - i.color (vertex color = Sprite.color) и uv (uvRect) продолжают работать.

shader "SpriteWave" {

    properties {
        _MainTex    ("Sprite",          2D)    = "white"
        _Tint       ("Tint",            Color) = (1, 1, 1, 1)
        _WaterLevel ("Water Level (Y)", Float) = 0.0
        _WaveAmp    ("Wave Amplitude",  Float) = 0.30
        _WaveFreq   ("Wave Frequency",  Float) = 1.0
        _DeepTint   ("Underwater Tint", Color) = (0.16, 0.45, 0.85, 1.0)
    }

    subshader {
        tags { "Queue" = "Transparent" }

        pass {
            blend  SrcAlpha OneMinusSrcAlpha
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn {
                    float3 pos   : POSITION;     // WORLD-позиция (батч строит world-space quad - Vec3 Phase 1)
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                };

                struct VsOut {
                    float4 pos   : SV_POSITION;
                    float2 uv    : TEXCOORD0;
                    float4 color : COLOR;
                    float2 world : TEXCOORD1;    // прокинутая world-позиция (xy)
                };

                VsOut vert(VsIn i) {
                    VsOut o;
                    o.pos   = mul(u_ViewProj, float4(i.pos, 1));
                    o.uv    = i.uv;
                    o.color = i.color;
                    o.world = i.pos.xy;         // a_Pos уже world-space
                    return o;
                }

                float4 frag(VsOut i) : SV_TARGET {
                    float4 c = _MainTex.Sample(_MainTex_sampler, i.uv) * i.color * _Tint;

                    // Волнистая поверхность: высота в этой колонке мира (u_Time.y = секунды).
                    float surf = _WaterLevel + sin(i.world.x * _WaveFreq + u_Time.y) * _WaveAmp;
                    if (i.world.y < surf) {
                        float depth = saturate((surf - i.world.y) * 0.5);
                        c.rgb = lerp(c.rgb, _DeepTint.rgb, depth * 0.8 + 0.15);
                    }
                    return c;
                }
            }
        }
    }
}
