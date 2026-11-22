# Fire2D Shaders - руководство

Документация по shader-системе Fire2D: формат `.shader`, инструмент `Fire2DShaderc`, runtime API.

Шейдеры пишутся **один раз на HLSL**, offline-компилятор Fire2DShaderc развёртывает их в 4 target'а (GLSL ES 3.00, MSL, HLSL, SPIR-V) и упаковывает в `.fgs`. Runtime берёт нужный blob под активный RHI-бэкенд.

---

## Содержание

1. [Быстрый старт](#быстрый-старт)
2. [Формат `.shader`](#формат-shader)
3. [Properties](#properties)
4. [Pass и render state](#pass-и-render-state)
5. [HLSL-программа](#hlsl-программа)
6. [Built-in переменные](#built-in-переменные)
   - [Освещение и 3D-хелперы](#освещение-и-3d-хелперы)
7. [Multi-compile variants](#multi-compile-variants)
8. [Multi-pass](#multi-pass)
9. [`#include`](#include)
10. [Compile error mapping](#compile-error-mapping)
11. [Render targets и post-processing](#render-targets-и-post-processing)
12. [Hot-reload](#hot-reload)
13. [Global keywords](#global-keywords)
14. [CMake integration](#cmake-integration)
15. [Runtime API](#runtime-api)

---

## Быстрый старт

`MyShader.shader`:

```glsl
shader "MyShader" {
    properties {
        _MainTex ("Texture", 2D)    = "white"
        _Tint    ("Tint",    Color) = (1, 1, 1, 1)
    }

    subshader {
        pass {
            blend SrcAlpha OneMinusSrcAlpha
            cull  Off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                struct VsIn  { float2 pos:POSITION; float2 uv:TEXCOORD0; float4 color:COLOR; };
                struct VsOut { float4 pos:SV_POSITION; float2 uv:TEXCOORD0; float4 color:COLOR; };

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
```

### Precision-типы (Unity-style: `fixed` / `half` / `float`)

Можно писать в стиле Unity: `float`/`floatN`, `half`/`halfN` и `fixed`/`fixedN`
(плюс матрицы `floatNxM`/`halfNxM`/`fixedNxM`) - порт Unity-шейдеров компилится
без правок.

- `float*` / `half*` - нативные HLSL-типы (glslang).
- `fixed*` - НЕ стандартный HLSL (это Unity CG/ShaderLab); Fire2DShaderc
  авто-инжектит алиас `fixed -> half`, поэтому `fixed4`/`fixed3`/... работают.
- **Точность.** Итоговую precision на GLSL ES 3.00 выбирает SPIRV-Cross
  (`precision mediump float;` по умолчанию + `highp` на матрицах/позициях/UBO),
  а не тип автора - как Unity: на desktop всё фактически `float`, на mobile/web
  возможна relaxed-точность. Аппаратного 16-бит `half`/lowp `fixed` это не даёт
  (тип = подсказка, не точная арифметика). Нужна детерминированная точная
  fixed-point математика - делай вручную на `int` (Q-формат); на GLES3 без
  64-бит int следи за переполнением умножения.

CMake:
```cmake
fire2d_add_shader(TARGET MyGame SHADER Shaders/MyShader.shader MODE EXTERNAL)
```

C++:
```cpp
auto shader   = Assets::LoadShader("MyShader.fgs");
auto material = std::make_shared<Material>(shader);
material->SetTexture("_MainTex", myTexture);
material->SetColor ("_Tint", { 1, 0.5f, 0, 1 });
mesh->SetMaterial(material);
mesh->Draw();
```

---

## Формат `.shader`

```
shader "Path/Name" {
    properties { ... }
    subshader {
        tags { "Queue" = "Transparent" }
        pass { ... }
        pass { ... }      // multi-pass
    }
    fallback "Path/Other"
}
```

Имена директив case-insensitive (`Shader` ≡ `shader`), имена properties и пользовательских строк - sensitive.

---

## Properties

Объявления делают значения **доступными в HLSL без декларации** (компилятор инжектит `cbuffer MaterialConstants` или `Texture2D` за тебя) и применяются как **дефолты для Material**.

```
properties {
    _Speed   ("Speed",          Float)        = 1.0
    _Cutoff  ("Alpha Cutoff",   Range(0, 1))  = 0.1
    _Tint    ("Tint",           Color)        = (1, 1, 1, 1)
    _Offset  ("Offset",         Vector)       = (0, 0, 0, 0)
    _MainTex ("Texture",        2D)           = "white"
}
```

### Типы

| Тип | HLSL | Default value |
|---|---|---|
| `Float` | `float` | число |
| `Range(min, max)` | `float` | число (для UI-слайдера) |
| `Color` | `float4` | `(r, g, b, a)` |
| `Vector` | `float4` | `(x, y, z, w)` |
| `2D` | `Texture2D` + `SamplerState` | `"white"` \| `"black"` \| `"gray"` \| `"normal"` \| `"path/to.png"` |

### Texture options

После default-значения **Texture2D** можно передать опции загрузки:

```
_Pixels ("Pixel Art", 2D) = "art.png" { Filter=Nearest, Wrap=Repeat, Mips=Off }
```

Применяются только к **default-текстуре** (загруженной по `path` или для built-in `white`/`black`/...). Текстуры, переданные через `Material::SetTexture`, используют свои опции (заданные при `Assets::LoadTexture` / `Texture::Create`).

| Опция | Значения |
|---|---|
| `Filter` | `Linear` (default), `Nearest` |
| `Wrap` | `Clamp`/`ClampToEdge` (default), `Repeat`, `Mirror`/`MirroredRepeat` |
| `Mips` | `Off` (default), `On`, `true`, `false` |

Для 1×1 built-in (`white`, `black`, ...) опции игнорируются - визуально не имеют значения.

### Built-in default-имена

| Имя | Что |
|---|---|
| `"white"` (или пустое) | 1×1 RGBA (1, 1, 1, 1) |
| `"black"` | 1×1 RGBA (0, 0, 0, 1) |
| `"gray"` / `"grey"` | 1×1 RGBA (0.5, 0.5, 0.5, 1) |
| `"normal"` / `"bump"` | 1×1 RGBA (0.5, 0.5, 1, 1) |
| любой другой | трактуется как path для `Assets::LoadTexture` |

---

## Pass и render state

```
pass "outline" {             // имя - опционально, для дебага
    tags { "LightMode" = "Forward" }   // опционально: Forward (дефолт) | ShadowCaster | DepthNormals - см. "Multi-pass"
    blend  SrcAlpha OneMinusSrcAlpha
    cull   Off
    zwrite Off
    ztest  LessEqual

    stencil {
        ref       1
        comp      Equal
        pass      Keep
        fail      Keep
        zfail     Keep
        readmask  255
        writemask 255
    }

    hlslprogram { ... }
}
```

| Директива | Значения |
|---|---|
| `blend src dst` | Zero, One, SrcAlpha, OneMinusSrcAlpha, DstAlpha, OneMinusDstAlpha, SrcColor, OneMinusSrcColor, DstColor, OneMinusDstColor |
| `blend src dst, srcA dstA` | разделённые color/alpha factors |
| `blendop op` | Add, Sub, RevSub, Min, Max (один op на color+alpha) |
| `blendop opColor, opAlpha` | разделённые color/alpha blend equation |
| `cull` | Off, Front, Back |
| `zwrite` | on, off |
| `ztest` | Never, Less, LessEqual, Equal, NotEqual, GreaterEqual, Greater, Always |
| `stencil { ref / comp / pass / fail / zfail / readmask / writemask }` | полный stencil state |

`blendop` задаёт blend equation (Unity `BlendOp`). По умолчанию `Add`
(`src*srcFactor + dst*dstFactor`). `Sub`/`RevSub` - вычитание, `Min`/`Max` -
покомпонентный экстремум (factors игнорируются GL для Min/Max). Требует `blend`
в том же pass'е (Unity-parity): без `blend ...` смешивание выключено и op
игнорируется. Алиасы имён: `Sub`=`Subtract`, `RevSub`=`ReverseSubtract`.
Примеры: additive glow - `blend One One`; "darken" - `blend One One` +
`blendop Min`; soft-subtract - `blend One One` + `blendop RevSub`.

> Не поддержано (core-GLES3 / single-RT): per-MRT индекс (`Blend N ...`),
> advanced blend equations (Multiply/Screen/Overlay - нужен
> `KHR_blend_equation_advanced`), `AlphaToMask`, `ColorMask` (нет RHI-поля).

---

## HLSL-программа

Внутри `hlslprogram { ... }` пишется обычный HLSL. Fire2DShaderc автоматически добавляет:

```hlsl
cbuffer EngineConstants : register(b0) { /* built-ins */ };

// если в properties есть не-textures:
cbuffer MaterialConstants : register(b1) { float4 _Tint; float _Cutoff; };

// для каждой Texture2D-property:
Texture2D    _MainTex : register(t0);
SamplerState _MainTex_sampler : register(s0);
```

Так что **просто используй имена** - `u_ViewProj`, `_Tint`, `_MainTex` доступны без декларации.

### Точное чтение текселя: `Load`

Для data-текстур (палитры, индексные страницы тайлов, LUT, таблицы параметров) нужен
тексель как есть - без фильтрации и UV-нормировки:

```hlsl
float4 v = _Palettes.Load(int3(x, y, 0));   // целые координаты текселя + mip
```

На GLSL ES 3.00 это `texelFetch`, которому нужен `sampler2D`: Fire2DShaderc строит для
такой текстуры dummy-sampler, и combined-sampler получает имя property (runtime биндит
юнит по нему, как у `Sample`).

**Одну текстуру читай одним способом** - либо `Sample`, либо `Load`. Если шейдер
делает с ней и то и другое, GLSL получает две пары; вторая (для `Load`) называется
`<имя>_fetch` и остаётся непривязанной.

### Pragma директивы

```hlsl
#pragma vertex   vert         // имя entry-функции VS
#pragma fragment frag         // имя entry-функции FS
#pragma multi_compile _ FOG_ON ALPHA_TEST   // см. ниже
```

### Vertex layout

Layout автоматически выводится из `struct VsIn` через SPIR-V reflection. Не нужно передавать `StandardVertexLayout` руками - packager пропишет `(location, format, offset, stride)` в bin.

Пример кастомного layout:
```hlsl
struct VsIn {
    float2 pos      : POSITION;     // location=0, float2
    float2 uv       : TEXCOORD0;    // location=1, float2
    float4 color    : COLOR;        // location=2, float4
    float3 velocity : TEXCOORD1;    // location=3, float3 - кастомный input
    float  lifetime : TEXCOORD2;    // location=4, float
};
```

Stride рассчитывается auto-tight-pack (sum of attribute sizes). Если нужно padding - передавай custom `VertexLayout` вторым аргументом в `Shader::Create`.

При отрисовке шаг берётся у буфера вершин меша (`IBuffer::Stride()`, `Mesh::Create` ставит
размер вершины), шаг шейдера - только у буфера без него: шейдер может объявить начало вершины
(pos, normal, uv, color у 64-байтной `VertexLit` - без tangent) и читать её по своим смещениям.

---

## Built-in переменные

Доступны во всех `.shader`-файлах **без объявления**. Заполняются `Shader::Bind` каждый кадр.

```hlsl
cbuffer EngineConstants : register(b0) {
    float4x4 u_ViewProj;       // главная камера
    float4x4 u_View;
    float4x4 u_Projection;
    float3   u_CameraPos;      // мировая позиция камеры (Unity _WorldSpaceCameraPos)
    float    _engine_pad0;
    float4   u_Time;           // (t/20, t, 2t, 3t)      Unity-style _Time
    float4   u_DeltaTime;      // (dt, 1/dt, smoothDt, 1/smoothDt)
    float4   u_Resolution;     // (w, h, 1/w, 1/h)        viewport size
    float4   u_SinTime;        // sin от 4 скоростей (t/8, t/4, t/2, t)
    float4   u_CosTime;        // cos от 4 скоростей
};
```

| Variable | Что | Пример |
|---|---|---|
| `u_ViewProj` | view × projection главной камеры | `o.pos = mul(u_ViewProj, float4(i.pos, 0, 1));` |
| `u_Time.y` | сек. с запуска приложения | `c.rgb *= sin(u_Time.y) * 0.5 + 0.5;` |
| `u_DeltaTime.x` | dt последнего кадра | motion-blur, fade |
| `u_Resolution.zw` | `(1/w, 1/h)` | screen-space эффекты (vignette, scanlines) |
| `u_SinTime.y` | `sin(t/4)` | дешёвая периодическая анимация |
| `u_CameraPos` | мировая позиция камеры (xyz) | `normalize(u_CameraPos - positionWS)` |

Полный список (u_InvViewProj, u_CameraForward/Up, u_NearFarFovAspect, u_Model) -
в CLAUDE.md, секция "Engine built-in uniforms".

### Освещение и 3D-хелперы

Как и `LinearEyeDepth`, Fire2DShaderc инжектит эти функции **только если pass
на них ссылается** - шейдеру без освещения они ничего не стоят.

3D-хелперы (только EngineConstants):

```hlsl
float3 ObjectToWorldNormal(float4x4 model, float3 normalOS); // верно и при неравномерном масштабе
float3 GetWorldSpaceViewDir(float3 positionWS);              // к камере; у ортокамеры = -forward

// Карта нормалей (имена Unity). Тангент вершины - VertexLit.tangent (MikkTSpace):
// xyz - рост U, w - знак битангента; B = cross(N, T) * w - вверх по картинке (+Y карты).
float4   ObjectToWorldTangent(float4x4 model, float4 tangentOS);   // w * знак det (зеркальный объект)
float3x3 CreateTangentToWorld(float3 normal, float3 tangent, float flipSign);   // строки T, B, N
float3   TransformTangentToWorld(float3 dirTS, float3x3 tangentToWorld);
float3   UnpackNormalScale(float4 packedNormal, float bumpScale);  // rgb * 2 - 1, xy * scale (glTF)
```
Встроенные Lit и SimpleLit: `_BumpMap` + `_BumpScale` под `#pragma multi_compile _ _NORMALMAP`
(`Model::CreateMaterial` включает его по карте файла); базис - из интерполированных N и T,
нормирует `InitializeInputData`. Подробно - CLAUDE.md "Карты нормалей - тангенты MikkTSpace".

Освещение сцены - `cbuffer LightConstants : register(b3)`, заливается движком в
`Scene::Render` из компонентов `Light` и `Scene::renderSettings` (ambient):

```hlsl
struct Light {
    float3 direction;            // от поверхности НА свет, единичный
    float3 color;                // color * intensity (render-space)
    float  distanceAttenuation;  // point/spot: 1/d^2 с гашением к range; spot - конус; directional = 1
    float  shadowAttenuation;    // тень: 1 - освещено, 0 - полная тень (Light.shadowStrength);
                                 // 1 у света без теней и при Renderer.receiveShadows = false
    float  volumetric;           // множитель в объёмном тумане (Light.volumetricIntensity)
};
int    GetLightCount();                          // до 16 (directional первыми, затем ближайшие к камере)
bool   LightInRange(int i, float3 positionWS);   // дешёвый отбор: point/spot вне range или конуса - false
Light  GetLight(int i, float3 positionWS);
float3 SampleAmbient(float3 normalWS);           // градиент небо/горизонт/земля
float3 LightingLambert(float3 lightColor, float3 lightDir, float3 normal);
float3 LightingSpecular(float3 lightColor, float3 lightDir, float3 normal,
                        float3 viewDir, float3 specular, float smoothness);  // нормированный Blinn-Phong
```

**Общий вход в освещение (как URP: `SurfaceData` + `InputData` + `UniversalFragmentPBR`).**
Шейдер описывает поверхность, движок считает свет: ambient с экранным AO (и AO
материала - меньший из двух), все источники с тенями, эмиссию. Новые возможности
освещения (AO-карты, лайтмапы, тени point/spot) приходят во все такие шейдеры сами.

```hlsl
struct SurfaceData {          // заполняй после InitializeSurfaceData() (умолчания ниже)
    float3 albedo;            // 1
    float  metallic;          // 0
    float  smoothness;        // 0.5
    float  specular;          // 0.5 = F0 4% (конвенция Blender); 0 - диэлектрик без бликов
    float  occlusion;         // 1: AO материала (с экранным - меньший)
    float3 emission;          // 0: не затеняется
    float  alpha;             // 1
};
struct InputData { float3 positionWS; float3 normalWS; float3 viewDirectionWS; float4 positionCS; };
SurfaceData InitializeSurfaceData();
InputData   InitializeInputData(float3 positionWS, float3 normalWS, float4 positionCS);   // нормаль нормализует, взгляд - сам
float4      FragmentLit(InputData input, SurfaceData surface);   // rgb + alpha
float3      LightingStandard(SurfaceData s, Light light, InputData i);   // модель SimpleLit на источник
float3      LightingStandard_GI(SurfaceData s, InputData i);             // её непрямой: albedo * (1 - metallic) * ambient
float3      LightingPBR(SurfaceData s, Light light, InputData i);        // GGX как URP Lit (#pragma lighting PBR)
float3      LightingPBR_GI(SurfaceData s, InputData i);                  // ambient + отражение окружения (EnvironmentBRDF)
BRDFData    InitializeBRDFData(SurfaceData s);                           // diffuse, specular (F0), roughness... как URP

float4 frag(VsOut i) : SV_TARGET {
    SurfaceData s = InitializeSurfaceData();
    s.albedo     = _MainTex.Sample(_MainTex_sampler, i.uv).rgb * _Tint.rgb;
    s.smoothness = _Smoothness;
    return FragmentLit(InitializeInputData(i.positionWS, i.normalWS, i.pos), s);   // i.pos - SV_POSITION
}
```

**Своя модель света** (как `Lighting<Имя>` у Unity Surface Shaders): прагма + функция на
источник; ambient, AO, тени и эмиссию по-прежнему считает `FragmentLit`.

```hlsl
#pragma lighting Toon
float3 LightingToon(SurfaceData s, Light light, InputData input) {   // light.color уже с долей AO
    float ramp = step(0.5, dot(input.normalWS, light.direction) * 0.5 + 0.5) * light.shadowAttenuation;
    return s.albedo * light.color * light.distanceAttenuation * lerp(0.4, 1.0, ramp);
}
```
- Прагма - в `hlslprogram` (или во включённом `.hlsli`), имя - `[A-Za-z_][A-Za-z0-9_]*`;
  кривое имя - ошибка Fire2DShaderc. Без прагмы (или `Standard`) - `LightingStandard`;
  `#pragma lighting PBR` - встроенная `LightingPBR` (GGX как URP Lit, её берёт встроенный `Lit`).
- Свой непрямой свет - необязательная `float3 Lighting<Имя>_GI(SurfaceData s, InputData i)`
  (как `Lighting<Имя>_GI` у Unity): ambient и отражения без затенения - экранный AO и
  `s.occlusion` множит `FragmentLit`. Нет её - `LightingStandard_GI`.
- Имена `SurfaceData`, `InputData`, `BRDFData`, `FragmentLit`, `LightingStandard`,
  `LightingPBR` (и их `_GI`), `Init*` - движковые (инжектятся по ссылке), свои типы и функции
  так не называй.
- Полупрозрачные материалы экранный AO не получают: движок снимает его текстуру после
  непрозрачного прохода (как URP для Transparent).

**Полный ручной контроль** (своя поверхность целиком: два слоя, отражения - мокрый асфальт
шоукейса): свой цикл по источникам теми же функциями. Пример (вход - `VertexLit`):

```hlsl
struct VsIn  { float3 pos : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; float4 color : COLOR; };
struct VsOut { float4 pos : SV_POSITION; float3 positionWS : TEXCOORD1; float3 normalWS : TEXCOORD2; };

VsOut vert(VsIn i) {
    float4 p = mul(u_Model, float4(i.pos, 1.0));
    VsOut o;
    o.pos        = mul(u_ViewProj, p);
    o.positionWS = p.xyz;
    o.normalWS   = ObjectToWorldNormal(u_Model, i.normal);
    return o;
}
float4 frag(VsOut i) : SV_TARGET {
    float3 n = normalize(i.normalWS);
    float3 c = SampleAmbient(n);
    for (int k = 0; k < GetLightCount(); ++k) {
        if (!LightInRange(k, i.positionWS)) continue;   // вне range / конуса - мимо (тени и затухание не считаются)
        Light l = GetLight(k, i.positionWS);
        c += LightingLambert(l.color * l.distanceAttenuation * l.shadowAttenuation, l.direction, n);
    }
    return float4(_Tint.rgb * c, 1.0);
}
```

**Экранный AO.** Pass, зовущий `GetAmbientOcclusion`, получает текстуру затенения кадра
(`_ScreenSpaceOcclusionTexture`, регистр - за свойствами и картой теней; движок привязывает
сам, без AO - белая; включается override'ом `AmbientOcclusion` объёма):

```hlsl
struct AmbientOcclusion { float indirect; float direct; };
AmbientOcclusion GetAmbientOcclusion(float4 positionCS);   // SV_POSITION фрагмента
// float3 c = SampleAmbient(n) * ao.indirect; ... radiance *= ao.direct;
```
`FragmentLit` применяет его сам. Только непрозрачным: полупрозрачные не пишут глубину
кадра - движок снимает текстуру после непрозрачного прохода (дальше - белая). Подробно -
CLAUDE.md "Экранный AO".

**Тени.** Pass, зовущий `GetLight(`, получает карту теней движка: `Texture2D _ShadowMap`
+ `SamplerComparisonState _ShadowMap_sampler` (регистр - сразу за Texture2D-свойствами,
движок привязывает её сам - глобальная текстура) и `float MainLightShadow(float3
positionWS)` (её зовёт `GetLight` для света с тенью). Каскад - первая сфера
`u_CascadeSpheres`, содержащая точку; выборка - `SampleCmpLevelZero` (1 или 3x3).
Свой отбрасыватель тени (вершины - в мир, затем):

```hlsl
o.pos = ShadowCasterPositionCS(positionWS, normalWS);   // сдвиг против acne + clip камеры света
```
Встроенный - `BuiltinShaders::ShadowCaster(twoSided)` (VertexLit, `ALPHA_TEST`); его
рисует движок для MeshRenderer/SkinnedMeshRenderer, если у шейдера материала нет своего
pass'а `LightMode = ShadowCaster` (см. "Multi-pass"). Подробно - CLAUDE.md "Тени".

Built-in `SimpleLit` (`BuiltinShaders::SimpleLit()`) - готовый вариант (тонкая обёртка над
`FragmentLit`): albedo/metallic/smoothness/specular/emission, `ALPHA_TEST`, и `INSTANCING_ON`
(`#pragma multi_compile _ INSTANCING_ON` - `Graphics::DrawMeshInstanced` включает
вариант сам, тот же материал годится и для MeshRenderer). Без света - built-in `Unlit`
(`BuiltinShaders::Unlit()`, как URP Unlit): `_MainTex * цвет вершин * _Tint`, те же
`ALPHA_TEST` / `INSTANCING_ON`, вершины `VertexLit`.

---

## Multi-compile variants

Keyword'ы порождают **варианты** шейдера, runtime переключает их через `Material::EnableKeyword`.

```hlsl
#pragma multi_compile _ ALPHA_TEST
#pragma multi_compile _ FOG_ON

// шейдер компилится в 2×2 = 4 варианта:
//   mask=00: baseline
//   mask=01: ALPHA_TEST
//   mask=10: FOG_ON
//   mask=11: ALPHA_TEST + FOG_ON

#ifdef ALPHA_TEST
    if (c.a < _Cutoff) discard;
#endif
#ifdef FOG_ON
    c.rgb = lerp(c.rgb, _FogColor.rgb, fog);
#endif
```

Runtime:
```cpp
material->EnableKeyword("ALPHA_TEST");  // переключает на variant с #define ALPHA_TEST
material->DisableKeyword("ALPHA_TEST");
material->IsKeywordEnabled("ALPHA_TEST");
```

Ключевое слово `_` (Unity convention) означает «нет keyword» - baseline. Так что `#pragma multi_compile _ ALPHA_TEST` это «**либо** baseline, **либо** ALPHA_TEST», а не «оба сразу».

Cartesian product N групп даёт `2^K` вариантов где K = sum of non-`_` keywords. Шейдеры с >63 keyword'ами не поддерживаются (mask = u64).

---

## Multi-pass

Один SubShader может иметь несколько `pass { }` блоков. `Material::Apply()` (через `Mesh::Draw`/`SpriteBatch`/`LineBatch`) автоматически рисует **каждый pass** последовательно.

```glsl
shader "Outline" {
    properties {
        _MainTex      ("Texture",  2D)            = "white"
        _OutlineColor ("Color",    Color)         = (0, 0, 0, 1)
        _OutlineWidth ("Width",    Range(1, 1.5)) = 1.1
    }

    subshader {
        pass {                  // Pass 1: outline (раздутый quad)
            blend SrcAlpha OneMinusSrcAlpha
            hlslprogram {
                ...
                o.pos = mul(u_ViewProj, float4(i.pos * _OutlineWidth, 0, 1));
                return float4(_OutlineColor.rgb, _OutlineColor.a * texAlpha);
            }
        }
        pass {                  // Pass 2: основной спрайт
            blend SrcAlpha OneMinusSrcAlpha
            hlslprogram { /* нормальный sprite */ }
        }
    }
}
```

Material делит **один UBO** + **один набор текстур** между всеми pass'ами (HLSL prefix injection одинакова). Для разных state'ов используй разные `pass { ... }` блоки с разными `blend/cull/...`.

### Проходы движка: тег `LightMode` (как URP)

Pass с тегом рисуется не обычной отрисовкой объекта, а соответствующим проходом движка:

```glsl
pass {
    tags { "LightMode" = "ShadowCaster" }   // Forward (без тега) | ShadowCaster | DepthNormals
    cull Back
    hlslprogram {
        #pragma vertex vert
        #pragma fragment frag
        VsOut vert(VsIn i) {                // свой сдвиг вершин (ветер, волны) - и в тени тоже
            VsOut o;
            o.pos = ShadowCasterPositionCS(mul(u_Model, float4(i.pos, 1.0)).xyz,
                                           ObjectToWorldNormal(u_Model, i.normal));
            return o;
        }
        void frag(VsOut i) { /* свой вырез: clip(...) */ }
    }
}
pass {
    tags { "LightMode" = "DepthNormals" }   // глубина и нормали для экранного AO
    hlslprogram {
        ...
        float4 frag(VsOut i) : SV_TARGET { return EncodeDepthNormals(i.normalWS, i.positionWS); }
    }
}
```
- **Forward** (без тега) - обычная отрисовка: `Mesh::Draw`, батчи, instancing берут только такие
  pass'ы, по порядку.
- **ShadowCaster** - карта теней (`Render::ShadowPass`); `ShadowCasterPositionCS` - сдвиг против
  acne + clip камеры света. Свой отбрасыватель работает с любой раскладкой вершин и отбрасывает
  тень и у полупрозрачного материала. `cull` задаёт сам pass (`ShadowCastingMode::TwoSided`
  на свой pass не действует).
- **DepthNormals** - проход глубины-нормалей экранного AO; выход - `EncodeDepthNormals(normalWS,
  positionWS)` (нормаль камеры * 0.5 + 0.5, повёрнутая к камере). Только непрозрачные материалы.
- Нет своего pass'а - движок берёт встроенный (нужна раскладка `VertexLit`, вырез - по
  `ALPHA_TEST` + `_MainTex`/`_Tint`/`_Cutoff` материала).
- У pass'ов может быть свой набор `multi_compile`: keyword'ы шейдера - объединение по pass'ам,
  материал включает их по имени, каждый pass берёт свои.
- Неизвестный LightMode - ошибка Fire2DShaderc ("unknown LightMode ... - expected Forward |
  ShadowCaster | DepthNormals"); в данных из кода - `Shader::Create` отказывает.
- Runtime: `Shader::PassLightMode(i)`, `IsForwardPass(i)`, `FindPass(ShaderLightMode)`;
  `Material::FindPass` / `IsForwardPass`; `Mesh::DrawSubMeshPass(index, material, pass)`.

---

## `#include`

Утилиты можно выносить в `.hlsli` файлы.

`Color.hlsli`:
```hlsl
float Luminance709(float3 rgb) {
    return dot(rgb, float3(0.2126, 0.7152, 0.0722));
}
float3 Desaturate(float3 rgb) {
    float l = Luminance709(rgb);
    return float3(l, l, l);
}
```

`PostFx.shader`:
```hlsl
hlslprogram {
    #include "Color.hlsli"
    ...
    c.rgb = Desaturate(c.rgb);
}
```

Поведение:
- `#include "name"` - путь относительно текущего файла
- Рекурсивные includes - поддерживаются
- Pragma-once-by-default - один и тот же файл (canonical absolute path) включается один раз
- При изменении `.hlsli` файлов hot-reload пересобирает зависимые шейдеры

Не поддерживается: `#include <system>` (system paths), полный C-препроцессор (`#define`/`#if`/`#ifdef` обрабатывает уже glslang на этапе компиляции).

---

## Compile error mapping

Препроцессор расставляет `#line N "filename"` директивы. glslang сразу даёт сообщение с **исходным** путём и строкой:

```
ERROR: E:/.../demos/PostFxDemo/PostFx.shader:36: '__BI_SampelTYPO' : no matching overloaded function
ERROR: E:/.../demos/PostFxDemo/Color.hlsli:6: 'BADSYMBOL' : unknown variable
```

Ошибки в auto-injected prefix помечаются `<auto-injected>:N` - явно понятно что код generated.

---

## Render targets и post-processing

```cpp
#include <Fire2D/Graphics/RenderTexture.h>

Graphics::RenderTextureOptions opts;
opts.sampleCount = 4;                 // MSAA
opts.hasDepth    = true;
auto rt = Graphics::RenderTexture::Create(640, 360, opts);

// В OnRender:
auto* dev = &GetDevice();

// 1. Рендер сцены в RT
dev->BindRenderTarget(rt->Handle());
dev->SetClearColor({...});
dev->Clear(RHI::ClearFlag_Color);
sceneMesh->Draw();
rt->Resolve();                         // MSAA → resolve texture (no-op без MSAA)

// 2. Fullscreen quad с post-effect в backbuffer
dev->BindRenderTarget(nullptr);
dev->SetViewport({0, 0, win.Width(), win.Height()});
postMaterial->SetTexture("_MainTex", rt->AsTexture());
fullscreenQuad->Draw();
```

MSAA на GLES3: главный FBO имеет multisample renderbuffer (color+depth), `Resolve()` blit'ит в обычную texture. После `Resolve` готовая texture доступна через `rt->AsTexture()` для sampling в шейдере.

---

## Hot-reload

`Application::Frame()` автоматически вызывает `AssetManager::TickHotReload`. Включается в коде один раз:

```cpp
void MyApp::OnInit() override {
    Assets::Current()->EnableShaderHotReload(true);
    // ...
}
```

Поведение:
- AssetManager `polls mtime` файлов (source `.shader` + `.hlsli` deps) каждые ~0.5 сек
- При изменении любого зависимого файла - subprocess `Fire2DShaderc.exe --emit-bin <source> -o <bin>`
- Re-parse + `Shader::ReloadPipelines(newAsset)` (mutating) - Material'ы продолжают работать
- В логе: `[INFO] Hot-reload: MyShader.fgs reloaded`

### Поиск Fire2DShaderc.exe

В порядке приоритета:
1. Env переменная `FIRE2D_SHADERC`
2. Рядом с running `.exe`
3. `./tools/Fire2DShaderc.exe` относительно `.exe`
4. Если не найден - один warning, дальше silent no-op

На shipping машинах (без source файлов / без shaderc) - silent no-op, игра ничего не теряет.

---

## Global keywords

Влияют на **все** Material'ы / Shader'ы при выборе variant'а. Полезно для game-wide настроек.

```cpp
Shader::EnableGlobalKeyword("QUALITY_LOW");
Shader::EnableGlobalKeyword("FOG_ON");

Shader::DisableGlobalKeyword("FOG_ON");
Shader::IsGlobalKeywordEnabled("FOG_ON");
```

Внутри `Shader::Bind`: per-material keyword mask OR'ится с глобальным набором. Шейдеры, не объявившие keyword в `multi_compile`, - не затронуты (для них `KeywordBit("FOG_ON") = 0`).

---

## CMake integration

```cmake
include(${CMAKE_SOURCE_DIR}/cmake/Fire2DShaders.cmake)

# Встроить в .lib/.exe как байт-массив:
fire2d_add_shader(TARGET MyEngine
                  SHADER Engine/Shaders/Sprite.shader
                  MODE   EMBED)        # default

# Сгенерировать .fgs рядом с .exe:
fire2d_add_shader(TARGET MyGame
                  SHADER Game/Shaders/PostFx.shader
                  MODE   EXTERNAL)
```

### `MODE EMBED`

- `.shader` → `--emit-cpp` → `.cpp` с `extern const uint8_t kShader_<Name>[]`
- `.cpp` добавляется в sources target'а → встраивается в `.lib`/`.exe`
- Для движковых built-in шейдеров (Sprite, Line) - игре не нужно таскать файлы

В коде потребитель:
```cpp
namespace Fire2D::Shading {
    extern const uint8_t kShader_Sprite[];
    extern const size_t  kShader_Sprite_Size;
}
IO::ShaderData data;   // #include <Fire2D/IO/Shader/ShaderSerialization.h>
auto shader = IO::ReadShaderData(Shading::kShader_Sprite, Shading::kShader_Sprite_Size, data)
                  ? Shader::Create(data) : nullptr;
```

### `MODE EXTERNAL`

- `.shader` → `--emit-bin` → `.fgs` рядом с `.exe`
- Файл становится игровым ассетом - грузится в runtime через `Assets::LoadShader`
- Удобно для пользовательских шейдеров (можно swap'ать без рекомпиляции)
- Hot-reload работает только с EXTERNAL шейдерами

В коде:
```cpp
auto shader = Assets::LoadShader("PostFx.fgs");
```

---

## Runtime API

### Material

```cpp
auto material = std::make_shared<Material>(shader);

// Скаляры/векторы
material->SetFloat ("_Speed",   2.0f);
material->SetVec2  ("_Offset",  { 1, 0 });
material->SetVec3  ("_Dir",     { 0, 1, 0 });
material->SetVec4  ("_Tint",    { 1, 1, 1, 1 });
material->SetColor ("_Tint",    rgba);                    // = SetVec4 alias
material->SetMatrix("_Custom",  mat4);                    // = SetMat4 alias

// Текстура
material->SetTexture("_MainTex", tex);

// Keywords
material->EnableKeyword ("ALPHA_TEST");
material->DisableKeyword("ALPHA_TEST");

// Применение
material->ApplyPass(0);                                    // ручной (multi-pass)
material->Apply();                                         // = ApplyPass(0)
uint32_t passCount = material->PassCount();
```

### Shader

```cpp
// Создание (выбирай нужный конструктор):
auto s1 = Shader::Create(data);                             // IO::ShaderData → pipeline
auto s2 = Assets::LoadShader("MyShader.fgs");       // файл / .fres → данные → pipeline (кэш AssetManager)

// Inspector
shader->PassCount();                                       // multi-pass
shader->Properties();                                      // ShaderProperty[]
shader->MaterialFields();                                  // UboField[]
shader->Samplers();                                        // SamplerBinding[]
shader->KeywordBit("FOG_ON");                              // 0 если не объявлен

// Global keywords (static)
Shader::EnableGlobalKeyword ("FOG_ON");
Shader::DisableGlobalKeyword("FOG_ON");
Shader::IsGlobalKeywordEnabled("FOG_ON");

// Hot-reload (вызывается AssetManager автоматически)
shader->ReloadPipelines(newAsset);
```

### Assets

```cpp
Assets::Current()->EnableShaderHotReload(true);
auto shader = Assets::LoadShader("Path.fgs");        // кэширован через weak_ptr
```

---

## Архитектурные детали

### Pipeline компиляции

```
.shader (HLSL) ─→ Parser ─→ AST
                    │
                    ▼
              preprocessor (#include, #line directives)
                    │
                    ▼
            BuildHlslPrefix (cbuffers + textures injection)
                    │
                    ▼
                  glslang
                    │
                    ▼              ┌─→ GLSL ES 3.00 (для GLES3 / WebGL2)
                 SPIR-V ─→ SPIRV-Cross ──→ MSL          (для Metal)
                                   │  └─→ HLSL          (для D3D11+)
                                   │
                                   └─→ raw SPIR-V       (для Vulkan)
                                                │
                                                ▼
                                         BinaryPackager
                                                │
                                                ▼
                                          .fgs
                                                │
                                                ▼
                                     IO::ReadShaderData → IO::ShaderData
                                                │
                                                ▼
                                    Shader::Create → N Pipelines
                                                │
                                                ▼
                                            Material
                                                │
                                                ▼
                                       Draw (auto multi-pass)
```

### Binary format

Текущая версия: **v14**.

| Section | Содержание |
|---|---|
| Header | Magic `F2DSHADR` + version |
| Shader name | PascalString |
| Properties | array of `ShaderProperty` (+ texture opts для 2D) |
| SubShaders | array of `{ tags, passes }` |
| Pass | `name + tags + RenderState + UBO reflection + samplers + vertexLayout + keywords + variants` |
| Variant | `keywordMask + (target × blob)` for each variant |
| Fallback | shader name |
| Hot-reload metadata | `sourcePath + .hlsli deps` (v7+) |

### Format history

| Version | Что добавлено |
|---|---|
| v1 | Initial format |
| v2 | Per-pass keyword list (для multi_compile variants) |
| v3 | Полный stencil state |
| v4 | `u_Time` в EngineConstants |
| v5 | `u_DeltaTime / u_Resolution / u_SinTime / u_CosTime` |
| v6 | Vertex layout reflection per-pass |
| v7 | Hot-reload metadata (sourcePath + deps) |
| v8 | Texture property options (Filter/Wrap/Mips) |
| v9 | `u_InvViewProj` в EngineConstants |
| v10 | `u_CameraForward` / `u_CameraUp` / `u_NearFarFovAspect` (3D) |
| v11 | Единый `Vertex` (float3 a_Pos у встроенных) |
| v12 | `u_Model` в EngineConstants |
| v13 | Цель DXIL (Direct3D 12) |
| v14 | Теги pass'а (`LightMode`) |

### Bindings

Фиксированная схема (Fire2DShaderc устанавливает, runtime ожидает):

```
binding=0  → EngineConstants UBO
binding=1  → MaterialConstants UBO
binding=2  → InstanceConstants UBO   (если pass ссылается на u_InstanceModels)
binding=3  → LightConstants UBO      (если pass ссылается на GetLight/SampleAmbient/...)
unit=2..N  → samplers (по порядку Texture2D-properties)
```

GLSL ES 3.0 не поддерживает `layout(binding=N) uniform Block`, поэтому GLES3Device после `glLinkProgram` явно вызывает `glUniformBlockBinding(program, blockIndex, bindingPoint)`.

### Матрицы

C++ `Mat4` хранится **column-major** (как требует `glUniformMatrix4fv` без транспонирования). HLSL по умолчанию row-major; SPIRV-Cross эмитит `layout(row_major)` decoration на матрицах в UBO. В шейдере код выглядит как `vec4(...) * spvWorkaroundRowMajor(M)` - это row-vector × matrix, что для row-major-аннотированной column-major-памяти даёт правильный `M * v`.

Тот же byte layout работает для всех targets - write to UBO без транспонирования.

### CLI Fire2DShaderc

```
Fire2DShaderc --dump-ast       <input.shader> [-o <out.json>]
Fire2DShaderc --target=gles3|msl|hlsl|spirv  <input.shader> [-o <out>]
Fire2DShaderc --emit-bin       <input.shader>  -o <out.fgs>
Fire2DShaderc --emit-cpp       <input.shader>  -o <out.cpp>
```

`--dump-ast` - JSON-дамп AST для дебага парсера.
`--target=X` - текстовый вывод одного target'а для inspect'а.
`--emit-bin` - упаковка в `.fgs` (для `MODE EXTERNAL`).
`--emit-cpp` - генерация `.cpp` с byte-array (для `MODE EMBED`).
