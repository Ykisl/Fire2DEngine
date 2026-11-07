# Render backends: RHI backend vs GL context provider

Два независимых измерения — не смешивать:

| измерение | что это | где выбирается |
|---|---|---|
| **RHI backend** | чем рисуем (сейчас единственный — `gles3`) | compile-time, внутри движка |
| **GL context provider** | откуда берём OpenGL ES-контекст | `FIRE2D_RHI_BACKENDS` (CMake) + порядок попыток в рантайме |

Провайдеры:

| id | что делает | платформа |
|---|---|---|
| `gles3` | родной драйвер: WGL (`WGL_ARB_create_context_es2_profile`) / GLX / Cocoa | все |
| `angle` | EGL → D3D11 через ANGLE (`libEGL.dll` + `libGLESv2.dll` рядом с exe) | Windows x64 |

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

`Window` проходит список провайдеров по порядку:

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

`Window::IsValid()==false` → `Application::Initialize` возвращает `false` →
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

## Добавление нового RHI backend (например `d3d11`, `vulkan`)

1. `fire2d_render_backend_enabled(<id> …)` уже умеет читать список.
2. В `fire2d_apply_render_backends` добавить compile-definition движка
   (`FIRE2D_HAS_RHI_D3D11` и т.п.) и включить соответствующие source'ы.
3. В `fire2d_add_render_runtime` — таблицу runtime-файлов нового backend'а
   (свои DLL/ICD).
4. Рантайм: `RHI::CreateDevice()` получает выбор backend'а из
   `Application`/`WindowDesc`, `Window` — соответствующий context provider
   (для D3D11 провайдер контекста не нужен).
5. Проектам менять ничего не надо: они по-прежнему зовут
   `fire2d_add_render_runtime(TARGET …)` и получают файлы всех включённых
   backend'ов.
