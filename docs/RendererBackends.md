# Render backends: RHI backend vs GL context provider

Два независимых измерения — не смешивать:

| измерение | что это | где выбирается |
|---|---|---|
| **RHI backend** | чем рисуем: `d3d12` (Direct3D 12) или GL (`gles3`/`angle`) | `FIRE2D_RHI_BACKENDS` + порядок в рантайме (`Application`) |
| **GL context provider** | откуда берём OpenGL ES-контекст | `FIRE2D_RHI_BACKENDS` (CMake) + порядок попыток в рантайме |

Провайдеры:

| id | что делает | платформа |
|---|---|---|
| `gles3` | родной драйвер: WGL (`WGL_ARB_create_context_es2_profile`) / GLX / Cocoa | все |
| `angle` | EGL → D3D11 через ANGLE (`libEGL.dll` + `libGLESv2.dll` рядом с exe) | Windows x64 |
| `d3d12` | Direct3D 12: окно без GL-контекста, swapchain DXGI (не GL-провайдер - отдельный RHI backend) | Windows 10+ |

Дефолт `d3d12;gles3;angle`. `Application` пробует устройства по порядку сборки
(`d3d12`, затем GL); для GL окно само пробует провайдеры `gles3` → `angle`.
Override: `FIRE2D_RHI=d3d12|gles3|d3d12,gles3`, `FIRE2D_GL_PROVIDER=...` (только GL).

## CMake

```cmake
# Порядок = приоритет в рантайме. Дефолт: сначала родной, потом ANGLE.
set(FIRE2D_RHI_BACKENDS "gles3;angle" CACHE STRING "...")   # можно -D...

# ...после add_executable / fire2d_setup_target:
fire2d_add_render_runtime(TARGET MyGame)
```

`fire2d_add_render_runtime` делает POST_BUILD copy `libEGL.dll`,
`libGLESv2.dll`, `d3dcompiler_47.dll` из
`fire2dengine/external/angle/win64/` в папку exe — **только если** `angle`
включён в `FIRE2D_RHI_BACKENDS` и только на Windows. Список скопированного
пишется в target-property `FIRE2D_RENDER_RUNTIME` (пригодится упаковке/CI).
Если DLL нет — configure-time WARNING, сборка не падает (останется native).

Чистая native-сборка (без ANGLE в папке):

```
cmake -DFIRE2D_RHI_BACKENDS=gles3 ...
```

## Runtime

`WindowBackend_GLFW` проходит список провайдеров по порядку (публичный `Window`
только делегирует вызовы выбранному backend'у):

1. `native` — `glfwWindowHint(GLFW_OPENGL_ES_API)` + ES 3.0 (как раньше);
2. `angle` — полный `glfwTerminate()` + `glfwInit()` с
   `GLFW_CONTEXT_CREATION_API = GLFW_EGL_CONTEXT_API` + ES 3.0.

`GLFW_CONTEXT_CREATION_API` читается в `glfwInit()`, поэтому смена провайдера
требует ре-инициализации GLFW — это единственная причина terminate+init.

ANGLE в авто-порядок попадает **только если наши DLL лежат рядом с exe**
(`PinLocalAngleDlls` грузит их по абсолютному пути). Иначе можно случайно
подхватить чужой `libEGL.dll` из `PATH` (например Oculus/Electron) — был
реальный кейс при тестировании.

Диагностика в логе после создания окна:

```
[Fire2D][INFO] GL context provider: native | angle
[Fire2D][INFO] GL_VENDOR='...' GL_RENDERER='...' GL_VERSION='...'
```

Для ANGLE: `GL_RENDERER='ANGLE (... Direct3D11 vs_5_0 ps_5_0, D3D11-...)'`,
`GL_VERSION='OpenGL ES 3.0 (ANGLE 2.1.28524 ...)'`.

### Runtime override

```
FIRE2D_GL_PROVIDER=angle            # только ANGLE (тест/принудительно)
FIRE2D_GL_PROVIDER=native           # только родной драйвер
FIRE2D_GL_PROVIDER=angle,native     # порядок как в списке (тест фоллбэка)
```

Неизвестные значения — WARN, список из сборки сохраняется.

### Когда контекста нет вообще

`IGraphicsOutput::IsValid()==false` → `Application::InitInfrastructure` возвращает `false` →
`Run()` не запускает главный цикл и возвращает `false`, печатая:

```
Window creation failed: no usable OpenGL ES context provider. Windows: update
the GPU driver (it must expose WGL_ARB_create_context_es2_profile), do not run
over RDP, or put ANGLE (libEGL.dll + libGLESv2.dll) next to the exe.
Diagnostics: FIRE2D_GL_PROVIDER=native|angle.
```
и следом `Application::Run aborted (infrastructure init failed)`. Приложение
выходит штатно (`main` → код 2), без `assert(window != NULL)` из GLFW.

## Типичный кейс: «у дизайнера перестал запускаться редактор»

Лог до этого патча:

```
WGL: OpenGL ES requested but WGL_ARB_create_context_es2_profile is unavailable
glfwCreateWindow failed → gladLoadGLES2 failed → Assertion failed: window != NULL
```

Причины: обновление Windows подменило драйвер GPU на basic display; запуск по
RDP; драйвер Intel без ES2-профиля. Что делать пользователю:

1. поставить драйвер GPU с сайта производителя (не через Windows Update);
2. не запускать по RDP;
3. либо просто **положить ANGLE DLL рядом с exe** — `angle`-фоллбэк сам
   поднимется (в редактор они копируются `fire2d_add_render_runtime`).

Проверка окружения (PowerShell на машине пользователя):

```powershell
Get-CimInstance Win32_VideoController | Select-Object Name, DriverVersion, DriverDate, Status
$env:SESSIONNAME      # RDP-Tcp#… → удалённая сессия
```

## Добавление нового RHI backend (например `vulkan`)

По образцу `d3d12` (`src/RHI/D3D12/`):
1. В `fire2d_apply_render_backends` - compile-definition движка
   (`FIRE2D_HAS_<ID>`), исходники и место в `FIRE2D_RHI_ORDER`.
2. `GraphicsAPI` + ветка в `RHI::CreateDevice(GraphicsAPI)` (`src/RHI/CreateDevice.cpp`)
   и в `BackendOrder` Application (имя в `FIRE2D_RHI`).
3. Graphics output: бэкендам со своим swapchain'ом - `WindowSurface::None` +
   `NativeWindowHandle()`; устройство переопределяет `OwnsSwapchain()` / `Present`.
   Оконные возможности объявляются через `GraphicsOutputFeature`.
4. Шейдеры: цель в `ShaderBinaryTarget` + компиляция в Fire2DShaderc;
   `TargetForDevice` в `Shader.cpp`.
5. `Origin()` / `ClipSpaceDepthZeroToOne()` - верхний код (камера, батчи,
   `Primitives::Quad`, шейдерные экранные UV) подстраивается сам.
6. Runtime-файлы (если нужны) - в `fire2d_add_render_runtime`.

## Трассировка лучей

Только бэкенд `d3d12` с DXR-видеокартой (`IsFeatureSupported(DeviceFeature::RayTracing)`);
у GL - false. Остальные возможности бэкендов - `DeviceFeature` (таблица в CLAUDE.md). Руководство - [RayTracing.md](RayTracing.md).
