# Трассировка лучей (DXR)

Аппаратная трассировка лучей на Direct3D 12 (DXR 1.0 / 1.1): шейдеры
raygeneration / miss / closest-hit / any-hit, hit-группы, таблица шейдеров,
`DispatchRays`. Сцена собирается из обычных `MeshRenderer`'ов, материалы
SimpleLit и свет сцены доступны хит-шейдерам без ручной разметки буферов.

Где есть: D3D12-бэкенд и видеокарта с DXR (NVIDIA RTX / GTX 16+ с драйвером,
AMD RX 6000+, Intel Arc). Где нет (OpenGL ES / WebGL, старая видеокарта,
`FIRE2D_RAYTRACING=0`) - `Graphics::IsFeatureSupported(RHI::DeviceFeature::RayTracing) == false`, построение
сцены и `Dispatch` ничего не делают, игра показывает растр.

Пример - `demos/RayTracingDemo` (тени, отражения, A/B с растром).

## Быстрый старт

```cpp
#include <Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h>
#include <Fire2D/Graphics/RayTracing/RayTracingShader.h>
#include <Fire2D/Scene/RayTracingInstances.h>

// Один раз:
auto shader = Assets::LoadRayTracingShader("fres://RayTraced");   // assets/RayTraced.raytrace
Graphics::RayTracingAccelerationStructure scene;
Graphics::RenderTextureOptions o;
o.colorFormat = RHI::PixelFormat::RGBA16F;
o.randomWrite = true;                                              // RWTexture2D
auto output = Graphics::RenderTexture::Create(w, h, o);

// Каждый кадр, после движения объектов и камеры (OnLateUpdate):
scene.ClearInstances();
AddRayTracingInstances(scene, *GetScene());    // MeshRenderer'ы + свет сцены
scene.Build();                                 // BLAS новых мешей + TLAS
shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
shader->SetTexture("_Output", output);
shader->Dispatch("Raygen", w, h, 1, camera);   // false - трассировки нет

image->texture = output->AsTexture();          // UI Image / материал / пост-эффект
```

## Шейдер `.raytrace`

Обычный HLSL с атрибутами `[shader("...")]` (как `.raytrace` в Unity) - без
обёртки ShaderLab. `fire2d_add_assets` пекёт его в `.frt` (Fire2DShaderc + вшитый
DXC: DXIL-библиотека `lib_6_3` + отражение), ключ в `.fres` - путь без расширения.

```hlsl
#pragma max_recursion_depth 2

RWTexture2D<float4> _Output;          // выход
float4 _SkyColor;                     // глобальные переменные -> SetColor / SetFloat ...

struct Payload { float3 color; };
struct ShadowPayload { float visible; };

[shader("raygeneration")]
void Raygen() {
    uint2 px = DispatchRaysIndex().xy;
    RayDesc ray = GenerateCameraRay(px, DispatchRaysDimensions().xy);
    Payload p; p.color = 0;
    TraceRay(_RaytracingAccelerationStructure, RAY_FLAG_NONE, 0xFF, 0, 0, 0, ray, p);
    _Output[px] = float4(p.color, 1);
}

[shader("miss")]   void Miss(inout Payload p)             { p.color = _SkyColor.rgb; }
[shader("miss")]   void ShadowMiss(inout ShadowPayload p) { p.visible = 1; }

[shader("closesthit")]
void Hit(inout Payload p, in BuiltInTriangleIntersectionAttributes attr) {
    HitSurface s = GetHitSurface(attr);
    p.color = s.baseColor.rgb * SampleAmbient(s.normalWS) + s.emission;
}
```

### Прагмы

| Прагма | Что |
|---|---|
| `max_recursion_depth N` | глубина вложенных `TraceRay` (1 - только из raygen), 1..31 |
| `hitgroup Name closesthit=F anyhit=G` | hit-группа; без прагм - группа `<F>HitGroup` на каждый closest-hit |
| `raygeneration A B` / `miss A B` | порядок (индекс raygen для `Dispatch`, `MissShaderIndex` у `TraceRay`); по умолчанию - порядок в файле |
| `max_payload_size N` / `max_attribute_size N` | байт; по умолчанию - из шейдеров (DXIL RDAT) |
| `shader_model 6.5` | `lib_6_5` (`RayQuery`, `GeometryIndex()`); дефолт 6.3 - работает и на DXR 1.0 |

Индексы таблицы: raygen - порядок списка; miss - `MissShaderIndex` у `TraceRay`;
hit-группа - `RayContributionToHitGroupIndex + InstanceContribution`
(`RayTracingInstanceSettings::hitGroupIndex`). Локальных корневых аргументов
нет: всё через глобальные ресурсы.

Пока нет: intersection-шейдеров (процедурная геометрия), callable-шейдеров,
массивов ресурсов в space0, текстур кроме `Texture2D` / `RWTexture2D`,
`RWStructuredBuffer`.

### Ресурсы шейдера (space0)

Объявляй без `register(...)` - Fire2DShaderc назначит регистры и запишет
отражение; движок привязывает по имени:

| Объявление | C++ |
|---|---|
| `float _X; float4 _Y; float4x4 _Z;` (глобальные, `$Globals`) или свой `cbuffer` | `SetFloat` / `SetInt` / `SetVector` / `SetColor` (render-space) / `SetMatrix` |
| `Texture2D _Tex;` | `SetTexture(name, texture)` (не задана - белая) |
| `RWTexture2D<float4> _Out;` | `SetTexture(name, renderTexture)` - RT с `randomWrite` (обязателен) |
| `StructuredBuffer<T>` / `ByteAddressBuffer` | `SetBuffer(name, buffer)` - `BufferUsage::Storage`, `stride = sizeof(T)` |
| `RaytracingAccelerationStructure _Scene;` | `SetAccelerationStructure(name, scene)` |
| `SamplerState sampler_LinearClamp;` | по имени: point / linear / trilinear + clamp / repeat / mirror; или `SetSampler` |

### Встроенное движка (инжект по ссылке на имя)

- `cbuffer EngineConstants` (b0 space1) - те же поля, что у растровых шейдеров:
  `u_InvViewProj`, `u_CameraPos`, `u_CameraForward`, `u_Time`, ...;
  `u_Resolution` = размер запуска.
- Свет: `GetLightCount()`, `GetLight(i, positionWS)`, `SampleAmbient(n)`,
  `LightingLambert`, `LightingSpecular`, `u_LightPosition[i]` (b1 space1) - свет
  сцены, который положил `AddRayTracingInstances` (иначе - последнего рендера).
- `_RaytracingAccelerationStructure` - сцена движка (t0 space1). Своё объявление
  этого имени - обычный ресурс space0.
- `GenerateCameraRay(pixel, size)` - луч камеры через пиксель: строка 0 выхода -
  верх кадра, перспектива и орто.
- `HitSurface GetHitSurface(attr)` (closest-hit / any-hit):
  `positionWS`, `normalWS` (интерполированная, нет нормалей - грань),
  `faceNormalWS`, `frontFace`, `uv`, `color` (вершин), `baseColor`
  (`_Tint|_Color|_BaseColor` * `_MainTex|_BaseMap` * цвет вершин), `emission`,
  `metallic`, `smoothness`, `specular`, `alphaCutoff` (< 0 - без альфа-теста),
  `instanceIndex`, `subMesh`.
- Данные сцены напрямую: `_RayTracingInstances[InstanceIndex()]`,
  `_RayTracingGeometries`, `_RayTracingMaterials`, `_RayTracingBuffers[]`
  (вершины/индексы), `_RayTracingTextures[]`, `_RayTracingSampler`.

Лицевая сторона треугольника = обход против часовой стрелки (как в растре):
`HitKind() == HIT_KIND_TRIANGLE_FRONT_FACE`, `RAY_FLAG_CULL_BACK_FACING_TRIANGLES`
отсекает изнанку.

## Сцена: `RayTracingAccelerationStructure`

- `AddInstance(mesh, materials, objectToWorld, settings)` - снимок до
  `ClearInstances`. Материал сабмеша i - `materials[i]` (null - белый матовый).
- `AddRayTracingInstance(scene, meshRenderer)` / `AddRayTracingInstances(scene,
  scene, renderLayerMask)` (Scene/RayTracingInstances.h) - рендереры в позе кадра
  + свет сцены.
- `RayTracingInstanceSettings`: `mask` (`InstanceInclusionMask` у `TraceRay`:
  например маркеры огней с маской 0x02 не заслоняют свет теневых лучей с маской
  0x01), `hitGroupIndex`, `id` (`InstanceID()`), `doubleSided`.
- `Build()`: BLAS на каждый сабмеш меша (кэш между кадрами, освобождается с
  мешем; `InvalidateMesh` - вершины изменились), TLAS заново. Экземпляр TLAS =
  сабмеш: `InstanceIndex()` ведёт к его геометрии и материалу без
  `GeometryIndex()` (работает на DXR 1.0).
- Материал с `ALPHA_TEST` - экземпляр не-opaque (any-hit вызывается), порог в
  `HitSurface::alphaCutoff`.
- Вершины: позиция `float3` в начале вершины; нормаль/UV/цвет -
  `Mesh::GetVertexAttributes()` (`Vertex`, `VertexLit`, `.fmesh`, `Primitives` -
  сами; свой тип вершины - `Mesh::SetVertexAttributes`).

## RHI (низкий уровень)

`IRenderDevice`: `IsFeatureSupported(DeviceFeature::RayTracing)` (DXR 1.0) и `RayQuery` (DXR 1.1),
`CreateBottomLevelAS` (строится сразу), `CreateTopLevelAS` + `BuildTopLevelAS`
(каждый кадр; `AllowUpdate` - быстрое обновление при том же числе экземпляров),
`CreateRayTracingPipeline` (DXIL-библиотека + списки raygen/miss/hit-групп + число
регистров space0), `DispatchRays(RayTracingDispatchDesc)` - ресурсы space0 по
регистрам + глобальные ресурсы движка. Команды идут в кадр в порядке вызовов,
как отрисовки; выход можно сэмплить в том же кадре. Текстуры-выходы -
`TextureDesc` / `RenderTargetDesc::randomWrite`, данные - `BufferUsage::Storage`.

Корневая сигнатура конвейера: b0..b(n-1) space0 (корневые CBV), таблица t/u
space0, таблица s space0, b0/b1 space1, таблица t0..t3 space1, массивы без
границ space2 (ByteAddressBuffer) и space3 (Texture2D), статический сэмплер s0
space1.

## Проверка

- RenderTests `RayTracing/*` (`FIRE2D_RHI=d3d12`): попадание/промах, ориентация
  выхода, лицевая сторона, `InstanceID`, перспектива, пересборка TLAS,
  `GetHitSurface` (материалы, текстура, нормаль повёрнутого экземпляра, UV обоих
  треугольников с 16-битными индексами), глобальные переменные, теневые лучи с
  рекурсией. На GL и с `FIRE2D_RAYTRACING=0` - запасной путь.
- EngineTests `RayTracingAsset`: формат `.frt`, отражение настоящих фикстур
  (смещения `$Globals`, привязки, payload из RDAT), раскладка вершин.
