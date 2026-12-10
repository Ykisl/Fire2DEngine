# Fire2D - справочник для Claude

Этот файл загружается автоматически в каждый сеанс. Содержит всё необходимое
для работы без чтения исходников с нуля.

---

## Структура проекта

```
Fire2D/
├── fire2dengine/           # движок (библиотека)
│   ├── include/Fire2D/
│   │   ├── Audio/          # AudioEngine, AudioVoice, AudioClip, OneShotVoice,
│   │   │                   # AudioStream (PCM от producer-потока), Resampler,
│   │   │                   # SoundFont (SF2/SF3), MidiTrack (MIDI),
│   │   │                   # Spatializer/ (spatial DSP), AudioHandle.
│   │   │                   # AudioListener/AudioSource-компонент - в Scene/.
│   │   │                   # Полный spatial: docs/AudioSpatial.md
│   │   ├── Core/           # Application, AssetManager, Log, Action (делегат как в C#),
│   │   │                   # WeakRef + ObjectLifetime (ссылки на уничтоженные объекты)
│   │   ├── Graphics/       # BaseCamera, Texture (+ TextureFormatSupport), Shader, Material, Mesh,
│   │   │                   # Model (импорт .fmesh), Primitives, Sprite,
│   │   │                   # SpriteBatch, Vertex, VertexLit, VertexLayout,
│   │   │                   # LightConstants, GraphicsContext, Skeleton,
│   │   │                   # Skinning (CPU LBS), BoneWeight, BlendShape
│   │   │   ├── Volume/     # VolumeParameter, VolumeComponent (override), VolumeProfile,
│   │   │   │               # VolumeStack (смешанные объёмы камеры)
│   │   │   └── Text/       # Font (Sdf/Bitmap, страницы: свой атлас + атласы спрайтов,
│   │   │                       # кернинг), FontType, FontGlyph; данные - IO/Font (FontData)
│   │   ├── Input/          # Input, Keys, Gamepad (слот), GamepadTypes, GamepadDb,
│   │   │                   # GamepadDevice (IGamepadDevice), DualSense (триггеры),
│   │   │                   # Drivers/DualSenseProtocol; действия: InputControl,
│   │   │                   # InputBinding, InputAction, InputActionMap, InputRebind,
│   │   │                   # InputPrompts. Бэкенды/HID - src/Input/
│   │   ├── Math/           # Vec2/3/4, Mat3/4, Quat, Transform2D, Rect, Bounds,
│   │   │                   # Math.h (Clamp/Lerp/..), Mathf.h (Unity-style)
│   │   ├── Physics/        # Collider, CircleCollider, BoxCollider,
│   │   │                   # PhysicsWorld (Raycast/RaycastAll/Overlap)
│   │   ├── Localization/   # Language (ISO 639-1 + варианты перевода), Locale (BCP 47 / POSIX)
│   │   ├── Platform/       # GraphicsOutput, Window, Android entry, paths, dialogs, preferences
│   │   ├── Scene/          # Component, SpriteRenderer, MeshRenderer, Camera,
│   │   │                   # Light, RenderSettings, TextRenderer (текст в мире),
│   │   │                   # SkinnedMeshRenderer (кости-объекты, шейпкеи),
│   │   │                   # Volume + VolumeManager (вид кадра по зонам),
│   │   │                   # GameObject (Transform+иерархия), Scene
│   │   ├── Tilemap/        # TileBehavior, Tileset, Tilemap
│   │   │                   # (chunked, per-tile properties/logic, MoveAABB)
│   │   ├── UI/             # Canvas, RectTransform, Graphic (base),
│   │   │                   # Image, Text, SDFTextBatch, VertexSDFText,
│   │   │                   # EventSystem, PointerHandler, Selectable, Button
│   │   │   └── Text/       # RichText (parser StyledChar/Line), Utf8,
│   │   │                       # TextLayout (общая вёрстка UI Text + TextRenderer)
│   │   └── RHI/            # IRenderDevice, IShader, IBuffer, IPipeline,
│   │                       # ITexture, RHITypes
│   └── src/                # реализации
├── demos/
│   ├── Triangle/           # треугольник + Material + анимированный tint
│   ├── TexturedQuad/       # квад + Texture + Material
│   ├── Sprites/            # 5000 частиц + SpriteBatch
│   ├── DvdLogo/            # DVD-логотип + bounce
│   ├── CameraFlight/       # WASD-полёт камеры по 10k спрайтам
│   ├── SceneDemo/          # Scene-as-entity + Transform-иерархия +
│   │                       # физика (Collider+Raycast) + AssetManager + смена сцен
│   ├── AudioDemo/          # beep + SF2 live synth + MIDI playback
│   ├── TilemapDemo/        # мини-платформер: WASD+Space, Tilemap,
│   │                       # TileBehavior (шипы/пружины/монеты), slope-горка,
│   │                       # Physics::SweepCapsule/SweepAABB + TilemapCollider
│   ├── ShaderDemo/         # HLSL .shader pipeline (sprite + outline + keywords)
│   ├── PostFxDemo/         # post-fx через PostProcessStack (WAVE/GRAYSCALE/VIGNETTE)
│   ├── WaterDemo/          # headline post-fx: world-space вода (screen→world через
│   │                       # u_InvViewProj, волна/absorption/каустика/рефракция)
│   │                       # + post-fx occluder mask (excludeFromPostFx, M = A/B)
│   ├── SpriteMaterialDemo/ # SpriteRenderer.material (кастом-материал на спрайте):
│   │                       # SpriteWave.shader - подводный тинт по world.y + u_Time
│   ├── UiDemo/             # Canvas/RectTransform/Image - HP-бар, corner icon, центр-logo
│   │                       # (CanvasScaler автоматом подстраивает разрешение)
│   ├── InstancingDemo/     # GPU instancing: 4913 освещённых кубов (SimpleLit) в 17x17x17 grid,
│   │                       # один Graphics::DrawMeshInstanced -> 5 draw calls
│   ├── ModelDemo/          # 3D-модели glTF/OBJ/FBX (.fmesh) + Light + SimpleLit
│   ├── RayTracingDemo/     # трассировка лучей (DXR): тени, отражения, A/B с растром
│   ├── FontDemo/           # шрифты: гибридный HUD (цифры+значки из атласа монеток +
│   │                       # звезда отдельным файлом), bitmap из листа глифов (цифры
│   │                       # урона, имя над героем), sdf из TTF; 1 - pixel snap, 3 - 640x360
│   ├── InputDemo/          # геймпады: модель/семейство/связь, кнопки с подписями модели,
│   │                       # стики, сенсоры, тачпад, hex репорта; LED/вибрация/триггеры
│   ├── ActionsDemo/        # действия: подсказки по устройству, меню паузы с навигацией
│   │                       # геймпадом, переназначение с сохранением
│   └── SharedSerializationDemo/ # Engine/Serialization DLL + пользовательский
│                               # Behaviour в SharedDemoScripts.dll, IRIS round-trip
├── tests/
│   ├── Common/TestHarness.h # CHECK/CHECK_NEAR/Suite (общий, exit-code==failures)
│   ├── IrisTests/          # headless round-trip/ошибки IRIS, линкуется без Engine
│   ├── SceneSerializationTests/ # пользовательские Component/GameObject + lifecycle
│   ├── PhysicsTests/       # headless регрессия kinematic-коллизий (271 check)
│   │                       # exit code = failures; гонять после правок физики
│   └── EngineTests/        # headless регрессия НЕ-физических подсистем (541 check):
│                           # math/color/easing, IO-форматы, scene/anim/tween,
│                           # tilemap, UI-layout/parsers. Гонять после правок этих.
├── sandbox/src/Main.cpp    # пустая стартовая точка
└── build/                  # артефакты
```

---

## Сборка

### Критически важно: PATH

Перед любой сборкой из bash-терминала:

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
```

**Без этого g++.exe падает молча** (exit 1, stderr пустой) - конфликт DLL с другими MinGW в системе.

### Команды

```bash
cmake --build build/windows-mingw -- -j$(nproc)             # все таргеты
cmake --build build/windows-mingw --target DemoSceneDemo -- -j$(nproc)
```

### Пресеты

- `windows-mingw` (Debug, по умолч.)
- `windows-mingw-release`
- `windows-mingw-shared` (Engine + SerializationCore + SceneSerialization + GameScripts DLL)
- `windows-msvc` / `windows-msvc-release` (Visual Studio 2022, cl + Ninja)
- `web-emscripten`

Toolchain: MSYS2 UCRT64 GCC 15.2 в `C:\msys64\ucrt64\bin` + Ninja.

### MSVC (`windows-msvc`)

Пресет на Ninja + cl с `architecture`/`toolset` `strategy: external`: VS Code (CMake
Tools) и Visual Studio сами поднимают окружение MSVC; из консоли - "x64 Native Tools
Command Prompt" (или `vcvars64.bat`), затем `cmake --preset windows-msvc` и
`cmake --build --preset windows-msvc`. Из bash Claude: VS 2022 лежит в
`R:\VisualStudio\Versions\2022` - .bat с `call ...\VC\Auxiliary\Build\vcvars64.bat`
+ cmake (bash-кавычки ломают `cmd //c "... && ..."`). Сборка без предупреждений
(/W4 у движка), все тесты обеих сборок зелёные, ассеты, запечённые тулами MSVC, байт
в байт как у MinGW - кроме звука, перекодированного из `.ogg` (декод Vorbis в PCM и
дальше в QOA / PCM16: float-математика stb_vorbis даёт отличия в последних битах
между компиляторами; `.ogg` как есть, WAV и всё остальное - одинаковые).

Что настроено и почему:
- `/utf-8` (корень + PUBLIC у Fire2DEngine / Fire2DSerialization / Fire2DCompression):
  иначе cl читает исходники в кодовой странице системы и портит не-ASCII литералы
  (самоназвания языков), а в cp932 байты UTF-8 в комментарии "съедают" перевод строки.
- `/Zc:preprocessor` PUBLIC у Fire2DSerialization: `FIRE2D_JSON` использует
  `__VA_OPT__`, который есть только у стандартного препроцессора MSVC.
- CRT статический (`MultiThreaded[Debug]`, как `-static` у MinGW - .exe без VC++
  Redistributable), но ТОЛЬКО когда Fire2D - верхний проект: подключённый
  add_subdirectory'ем он наследует CRT игры (смешанный /MT + /MD не линкуется).
- Оконный .exe (`WIN32_EXECUTABLE`, Release-демо) под MSVC ждёт `WinMain`; Fire2DEngine
  добавляет таким .exe `/ENTRY:mainCRTStartup` - приложения пишут обычный `int main()`.
- `_CRT_SECURE_NO_WARNINGS` (getenv/sprintf).
- **Ловушки MSVC для кода**: предварительное объявление должно совпадать с определением
  по `class`/`struct` (MSVC кодирует это в имени символа: `class SequenceImpl;` при
  `struct SequenceImpl {}` = LNK2019); GCC-атрибуты (`__attribute__`) - под
  `#if defined(__GNUC__)`; отладочная куча MSVC затирает освобождённое (0xDD) - чтение
  объекта после Destroy + PurgeDestroyed ловится, под MinGW "работало".
- `windows-mingw-shared` (DLL) под MSVC не проверялся - пресета нет.

### Добавить новый демо

1. Создать `demos/MyDemo/src/Main.cpp` и `demos/MyDemo/CMakeLists.txt` (скопировать из `demos/SceneDemo/`).
2. Добавить `add_subdirectory(demos/MyDemo)` в корневой `CMakeLists.txt`.

### Бэкенды рендера: Direct3D 12 / OpenGL ES (native / ANGLE)

`FIRE2D_RHI_BACKENDS` - упорядоченный список: `d3d12` (Direct3D 12, Windows),
`gles3` (родной WGL/GLX) и `angle` (Windows: EGL → D3D11). Дефолт
`d3d12;gles3;angle`: Direct3D 12, не поднялся (нет D3D12 / драйвера) - OpenGL ES
(родной драйвер, при неудаче - ANGLE). Порядок устройств рантайм получает из
сборки (`FIRE2D_RHI_ORDER`); `Application` пробует по очереди: окно под бэкенд
(GL-контекст или поверхность без клиентского API) + устройство, не вышло - окно
закрывается, следующий. Лог: `Render backend: Direct3D 12 | OpenGL ES 3`.
- Override: `FIRE2D_RHI=d3d12 | gles3 | d3d12,gles3`; D3D12 debug layer -
  `FIRE2D_D3D12_DEBUG=1` (сообщения слоя - в лог на каждом Present).
- Существующий каталог сборки хранит старый список в кэше CMake - передай
  `-DFIRE2D_RHI_BACKENDS="d3d12;gles3;angle"` (или чистый configure).
- D3D12-бэкенд - см. раздел "Direct3D 12 + DXIL" ниже.

```cmake
fire2d_setup_target(MyGame)
fire2d_add_render_runtime(TARGET MyGame)   # копирует ANGLE DLL в папку exe
```

- Копируются только DLL включённых провайдеров (native их не имеет).
- ANGLE DLL лежат в `fire2dengine/external/angle/win64/` (README + BSD-3
  LICENSE там же): `libEGL.dll`, `libGLESv2.dll`, `d3dcompiler_47.dll`.
- Рантайм: GLFW window backend пробует провайдеры по порядку (смена =
  terminate+init GLFW: `GLFW_CONTEXT_CREATION_API` читается в `glfwInit`). В лог пишется
  `GL context provider: native|angle` + `GL_VENDOR/GL_RENDERER/GL_VERSION`.
- Override для тестов и диагностики: `FIRE2D_GL_PROVIDER=native|angle|angle,native`.
- Нет контекста вообще → `Application::Run()` возвращает `false` (без
  assert'а GLFW), в логе - actionable-текст с причиной.

Детали, таблица провайдеров и разбор кейса «редактор не запускается у
дизайнера»: `docs/RendererBackends.md`.

---

## Архитектура (слои снизу вверх)

```
Application (Game Loop + активная Scene через unique_ptr)
    ↓
Scene (OnLoad/OnUnload, Instantiate, PhysicsWorld, SpriteBatch)
    ↓
Platform/IGraphicsOutput  +  Input  +  Physics  +  Audio  +  Tilemap
    ↓
RHI (IRenderDevice / GLES3Device)
    ↓
Graphics (Shader/Texture/Mesh/Material/SpriteBatch/BaseCamera)
    ↓
Math (Vec2/Mat4/Rect/Mathf…)
```

---

## Application - инфраструктура

Application - `IGraphicsOutput`, RHI, game-loop, AssetManager. Оконный вывод реализует
`IWindowGraphicsOutput`; игровая логика - в `GameObject`'ах внутри `Scene`.

```cpp
class Game : public Fire2D::Application {
public:
    Game() : Application({"Title", 1280, 720}) {}

    // OnPreInit - до создания Window/RHI/Audio. Здесь читай settings (.ini /
    // .json) и подменяй desc. desc уже содержит значения, переданные в ctor.
    void OnPreInit(WindowDesc& desc) override {
        auto s = ReadMySettings();          // твоя функция I/O
        desc.width      = s.width;
        desc.height     = s.height;
        desc.fullscreen = s.fullscreen;
        desc.vsync      = s.vsync;
    }

    void OnInit() override {
        // Здесь Window/RHI/Audio уже доступны. Переключаемся на сцену.
        LoadScene(std::make_unique<GameScene>());
    }

    void OnRender() override {}   // ImGui-оверлей; обычно не нужен
    void OnShutdown() override {}
};

int main() { Game{}.Run(); }
```

### WindowDesc

```cpp
struct WindowDesc {
    std::string title       = "Fire2D";
    uint32_t    width       = 1280;
    uint32_t    height      = 720;
    bool        fullscreen  = false;   // borderless на primary monitor
    bool        vsync       = true;
    bool        resizable   = true;
    int         monitor     = 0;       // -1 = primary
    bool        visible     = true;    // окно всегда создаётся скрытым: true - Application
                                       // показывает его после первого кадра (без белого
                                       // окна на время OnInit/загрузки), false - не
                                       // показывается вовсе (тулы, тесты, readback)
};
```

### GraphicsOutput и runtime mutation окна

`GetGraphicsOutput()` возвращает базовый `IGraphicsOutput&`: размер, `SwapBuffers`,
`NativeWindowHandle`, `GLProcLoader`, refresh rate и feature-флаги. Возможности можно
получить маской либо проверить по одной:

```cpp
auto& output = GetGraphicsOutput();
GraphicsOutputFeatures features = output.GetGraphicsOutputFeatures();
if (output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::DisplayRefreshRate)) {
    double hz = output.RefreshRate();
}
bool hasGL = output.HasGLContext();
```

Оконные операции живут в `IWindowGraphicsOutput`. `GetWindowGraphicsOutput()` возвращает
`nullptr`, если у текущего вывода нет `GraphicsOutputFeature::WindowEvents`:

```cpp
if (auto* w = GetWindowGraphicsOutput()) {
    w->SetSize(1920, 1080);     // меняет windowed-size (если не fullscreen)
    w->SetFullscreen(true);     // toggle на лету; запоминает прежний windowed
    w->SetVSync(false);
    w->SetTitle("New title");
}
```

`IWindowGraphicsOutput::IsFullscreen()` / `IsVSync()` - текущее состояние. `IsFocused()` /
`IsMinimized()` - фокус ввода и свёрнутость (пауза игры в фоне).

**Окно появляется с готовым кадром**: создаётся скрытым и оконным, `Application`
показывает его (`Window::Show()`) после первого нарисованного кадра и тут же выводит
кадр ещё раз (Present в скрытое окно на части драйверов на экран не попадает).
Fullscreen (из `WindowDesc` или `SetFullscreen` до показа) включается в `Show()` -
окно на мониторе GLFW показывал бы сразу. Долгий `OnInit` = позже появившееся окно,
а не белое: тяжёлую загрузку - в экран загрузки (async preload ниже). `IsVisible()`.

### Android graphics output

Android использует тот же `Window` facade и `IWindowGraphicsOutput`, но backend -
`src/Platform/Android/WindowBackend_Android.cpp`: `NativeActivity` +
`android_native_app_glue`, EGL/GLES3. GLFW в Android-сборку не входит. Backend
пересоздаёт EGL surface по `APP_CMD_INIT_WINDOW` / `APP_CMD_TERM_WINDOW`, ждёт resume
вместо рендера без surface и переводит основной палец в `MouseButton::Left`.
`RefreshRate()` пока возвращает 0 (refresh-snap выключен).

Точка входа приложения:

```cpp
#ifdef __ANDROID__
#include <Fire2D/Platform/Android.h>

extern "C" void android_main(android_app* app) {
    Fire2D::Platform::SetAndroidApp(app);
    Game game;
    game.Run();
}
#else
int main() { Game game; game.Run(); }
#endif
```

Android target - `SHARED` library, а `fire2d_add_android_apk(TARGET Game PACKAGE_NAME
com.example.game)` добавляет NDK glue непосредственно в target (иначе linker может
выбросить `ANativeActivity_onCreate`), генерирует manifest, упаковывает `.so` и подписывает
debug APK через SDK build-tools без Gradle. Путь пишется в target-property
`FIRE2D_ANDROID_APK`.

Кросс-сборка использует host cooker'ы: сначала собрать `windows-mingw`, затем задать
`FIRE2D_HOST_TOOLS_DIR` (preset `android-arm64` уже указывает на этот каталог) и
`ANDROID_NDK_HOME`. `android-x86_64` - ABI для эмулятора. Подробная команда - README.
На Android включены `Triangle` и `UiDemo`. `.fres` автоматически добавляется в APK
assets по target-property `FIRE2D_PACK_OUTPUT`; `FresMount` сначала ищет файл на диске,
а затем читает относительный путь через `AAssetManager` без распаковки на диск.

### Android plugins (Java/JNI)

Игра выбирает plugins сама; движок не знает конкретные SDK. Java host живёт в
`android/src/com/fire2d/engine/`: `Fire2DActivity : NativeActivity`,
`Fire2DPlugin`, `Fire2DPluginManager`. Plugin получает `onCreate/onStart/onResume/
onPause/onStop/onDestroy`, `onActivityResult`, `onRequestPermissionsResult` и
`onMessage`. Регистрация - через manifest `PLUGIN_CLASSES` или ServiceLoader;
`registerPlugins()` в Activity можно переопределить для ручной регистрации.

APK helper принимает `PLUGIN_SOURCES` (файлы или каталоги Java) и `PLUGIN_CLASSES`.
Java компилируется через JDK + D8 в `classes.dex`; Activity явно загружает
`android.app.lib_name`, чтобы native methods были видны app classloader'у.

C++ сторона:

```cpp
Platform::SetAndroidPluginMessageHandler("my-plugin", [](const std::string& message) {
    // Выполняется в главном Frame, а не на произвольном Java thread.
});
Platform::SendAndroidPluginMessage("my-plugin", "json-or-own-payload");
Platform::ClearAndroidPluginMessageHandler("my-plugin");
```

`ScopedJniEnv` и `JniGlobalRef` (`Platform/AndroidJni.h`) закрывают attach/detach,
global refs и JNI exception handling. Сообщения до готовности Application хранятся,
затем доставляются через `Application::PostToMainThread`; задачи, отправленные во
время drain, выполняются на следующем кадре. Данные и протокол - ответственность игры.

Прямой packaging сейчас поддерживает code-only Java plugins. AAR resources,
manifest merge, транзитивные Maven dependencies и R8 требуют Gradle-варианта
упаковки следующим этапом.

### Жизненный цикл Application

```
Run()
 ├─ OnPreInit(desc)                       ← user settings → WindowDesc
 ├─ InitInfrastructure(desc)              ← IGraphicsOutput + RHI + Audio + Scene
 ├─ OnInit()                              ← обычно: LoadScene(make_unique<StartScene>())
 ├─ ApplyPendingSceneSwap()               ← если LoadScene вызван в OnInit - применить сразу
 └─ loop Frame():
     ├─ [0..N] Scene::FixedUpdate(step):
     │    ├─ OnFixedUpdate у объектов
     │    └─ PhysicsWorld::Step()         ← OnTriggerEnter/Stay/Exit
     ├─ Scene::Update(dt):
     │    ├─ FlushPending                 ← m_Pending → m_Objects
     │    ├─ OnStart (первый кадр)
     │    ├─ OnUpdate                     ← основная логика, движение
     │    ├─ OnLateUpdate                 ← camera follow, UI-привязки
     │    └─ PurgeDestroyed               ← OnDestroy, чистка parent/child
     ├─ Scene::Render():                  ← единый sorted-проход по Renderer'ам
     │    ├─ Pass 1: OPAQUE      (queue <2500, ztest+zwrite, front-to-back)
     │    ├─ scene-color grab    (если post-эффект просит refraction)
     │    ├─ Pass 2: TRANSPARENT (queue ≥2500, ztest-only, back-to-front)
     │    │                       включая CanvasRenderer (queue 4000, поверх)
     │    └─ Pass 3: depth-off + Debug:: overlay (LineBatch flush)
     ├─ Application::OnRender()           ← инфра-оверлей (ImGui); обычно не нужен
     └─ ApplyPendingSceneSwap()           ← смена сцены в конце кадра
 └─ OnShutdown()                          ← после цикла, пока наследник жив (native)
```

`OnShutdown` зовётся из `Run()` после выхода из цикла - тогда переопределение
наследника ещё доступно (из деструктора `Application` виртуальный вызов дошёл бы
только до базового пустого). Деструктор вызывает его, только если `Run()` этого не
сделал.

### Методы Application

```cpp
Scene& GetScene()                                 // текущая активная сцена
void   LoadScene(std::unique_ptr<Scene>)          // сменить сцену (в конце кадра или сразу из OnInit)
void   Quit()                                     // выйти как по закрытию окна: кадр доигрывается,
                                                  // затем OnShutdown и возврат из Run() (меню "Выход",
                                                  // тулы/тесты на N кадров). IsQuitting() - уже вызван
template<T> T* Instantiate(...)                   // shortcut → m_Scene->Instantiate<T>()

IGraphicsOutput&        GetGraphicsOutput()
IWindowGraphicsOutput*  GetWindowGraphicsOutput() // nullptr для неоконного вывода
void  PostToMainThread(std::function<void()>)     // thread-safe; выполнение в главном Frame
RHI::IRenderDevice&     GetDevice()
AssetManager&       GetAssets()
AudioEngine&        GetAudio()

void  SetFixedStep(float dt)                      // по умолч. 1/50 = 50 Гц
float FixedStep() const
```

**Предел догона fixed-step'а** (Unity `Time.maximumDeltaTime`):
```cpp
Time::SetMaximumDeltaTime(0.1f);   // default 1/3 s; 0 = без предела
```
Длинный кадр (hitch, перетаскивание окна, брейкпоинт, загрузка) кладёт в аккумулятор
не больше `MaximumDeltaTime()` - прогоняет `<= max / FixedStep` шагов, остаток
выбрасывается: логика отстаёт от wall-clock, а не догоняет пачкой (spiral of death,
всплеск звука у игр, которые пишут звук из fixed-step'а). `Time::DeltaTime()` в
`OnUpdate` остаётся измеренным dt. Часы кадров стартуют ПОСЛЕ `OnInit` - время
загрузки не попадает в dt первого кадра.

**Номер кадра** (Unity `Time.frameCount`): `Time::FrameCount()` - `Application::Frame`
увеличивает его в начале кадра (до первого - 0). Для работы "раз за кадр" из
нескольких мест (скиннинг меша, который рисуют несколько камер и трассировка).
Свой цикл без Application (тулы, тесты) двигает его сам: `Time::SetFrameCount(n + 1)`.

### Профайлер кадра - `FrameProfiler` (время CPU и GPU по этапам)

```bash
FIRE2D_PROFILE=1   ./Game.exe     # отчёт в лог каждые 120 кадров
FIRE2D_PROFILE=600 ./Game.exe     # каждые 600 (среднее за окно - живая сцена не скачет)
```
```
Profile (600 frames): frame 21.42 ms (46.7 fps)
      GPU ms    CPU ms   stage
       21.41      4.46   Render
        0.80      1.25     Shadows
       18.85      1.74     Screen camera
       10.18      1.37         Opaque
        6.22      0.01           March          <- отрезки эффектов стека (VolumetricFog)
           -     16.28   Present (CPU, incl. vsync wait)
```
```cpp
#include <Fire2D/Core/ProfileScope.h>
{ FIRE2D_PROFILE_SCOPE("Terrain");      ... }   // CPU + GPU (метки времени устройства)
{ FIRE2D_PROFILE_CPU_SCOPE("AI tick");  ... }   // только CPU (вне рендера)
auto& p = FrameProfiler::Instance(); p.SetEnabled(true); p.reportInterval = 300;   // кодом
```
- Отрезки вложенные, ключ - путь ("Render/Screen camera/Scene/Opaque"): одноимённые в
  разных местах не сливаются, повтор пути за кадр суммируется; порядок - первого входа.
- Встроенные отрезки: Update, Render (Shadows, Target cameras + имя объекта камеры,
  Screen camera: Scene/Opaque/Transparent, Post-processing + имя каждого эффекта стека
  и его проходов, Lens flares, Bloom, Frame output), Present.
- GPU - метки времени устройства: `IRenderDevice::BeginGpuTimer(name)` / `EndGpuTimer()` /
  `ReadGpuTimings(out)` (`RHI::GpuTiming`: имя, глубина, мс), `DeviceFeature::GpuTimestamps`.
  D3D12 - query heap TIMESTAMP (до 1024 меток на кадр, разрешаются в Present, читаются
  через кадр); GL - `EXT_disjoint_timer_query` (кадр с GL_GPU_DISJOINT отбрасывается).
  Без поддержки - колонка GPU "-". Выключенный профайлер - ноль работы.
- GPU-время отрезка - стена между метками: на GL, где драйвер отдаёт команды по ходу
  записи, оно включает простой GPU в ожидании CPU.
- Тесты: RenderTests `DeviceFeatures` (GpuTimestamps: время кадра приходит, вложенность и порядок отрезков, внешний содержит внутренний).

### Фиксированное внутреннее разрешение (pixel-art / ретро)

Unity Pixel Perfect Camera / Godot viewport stretch: сцена рисуется в RT ровно W x H,
present масштабирует его в окно, остаток окна - чёрные поля.
```cpp
SetRenderResolution(320, 180);                               // Integer (дефолт)
SetRenderResolution(320, 180, Render::PresentScaling::Fit);
SetRenderResolution(0, 0);                                   // выключить (дефолт): разрешение окна
RHI::Viewport vp = PresentViewport();   // куда лёг кадр (пиксели окна, bottom-left)
```
- `Integer` - наибольший ЦЕЛЫЙ масштаб по центру (все пиксели одного размера, но
  поля и сверху/снизу, если высота окна не кратна H); окно меньше кадра -> падает в
  `Fit` (не обрезает). `Fit` - во всю высоту (или ширину) с сохранением пропорций,
  масштаб нецелый. `Stretch` - всё окно. Математика - `Render::ComputePresentViewport(...)`.
- **Нецелый масштаб без "пляшущих" пикселей**: `Fit`/`Stretch` выводят кадр через
  sharp bilinear (`FinalPost` `_SHARP_UPSCALE`) - внутри пикселя его точный цвет,
  все пиксели одного размера, сглажен только один выходной пиксель на стыке. Голый
  Nearest на 5.5x давал бы строки по 5 и 6 пикселей (дрожь при прокрутке).
- Камера получает viewport W x H; scene-RT - Nearest при `Integer`, Linear при
  `Fit`/`Stretch` (нужен sharp bilinear). В тот же RT идут post-fx и оверлей
  `OnRender`. Canvas масштабируется от W x H (CanvasScaler видит внутреннее разрешение).
- **Мышь остаётся в пикселях окна**: `Input::MousePosition()`, `ScreenToWorld`,
  EventSystem-хиттест координаты НЕ переводят - в игре с фиксированным разрешением
  переводи сам через `PresentViewport()` (мышь Y-down, вьюпорт bottom-left).
- Можно менять на лету (настройка масштаба, ресайз): RT пересоздаётся по размеру.

---

## Scene - полиморфная сущность

Каждая сцена - класс-наследник `Scene` с `OnLoad()`.

```cpp
class GameScene : public Fire2D::Scene {
public:
    void OnLoad() override {
        auto* cam = Camera::CreateOrthographic(*this, 20.0f);   // 2D-камера, сразу главная
        cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };  // фон экрана (Unity Camera.backgroundColor)

        auto* player = Instantiate<Player>();
        Instantiate<SpawnManager>(player);
    }

    void OnUnload() override { /* перед выгрузкой - сохранить state */ }
};
```

**Методы:**

```cpp
// Фон экрана - НЕ на сцене (Unity-parity). Чистится MainCamera->backgroundColor
// (Camera.backgroundColor + clearFlags). См. секцию Camera ниже.

virtual void OnLoad()   = 0;                      // наполнение сцены
virtual void OnUnload() = 0;                      // перед Clear

template<T, Args...> T* Instantiate(Args...)      // создать объект в сцене
Application*  GetApplication()                    // доступ к app (SetFixedStep и т.п.)
PhysicsWorld& GetPhysics()                        // физ-мир сцены

void Clear()                                      // уничтожить все объекты
std::size_t ObjectCount() const

static std::unique_ptr<Scene> LoadFromFile(path); // ЗАГЛУШКА - логирует warning
```

**Смена сцены:**

- Из `Application::OnInit()` - `LoadScene(make_unique<X>())` применяется сразу до первого кадра.
- Из `GameObject` - `GetScene()->GetApplication()->LoadScene(make_unique<X>())` применяется в конце кадра.
- `OnLoad()` вызывается после того как старая сцена выгружена, `PhysicsWorld` новой зарегистрирован в `Physics::Current()`.

---

## GameObject - базовый объект сцены

### Lifecycle

```cpp
class Player : public Fire2D::GameObject {
public:
    // OnInit - сразу при Instantiate (m_Scene установлен). Аналог Awake.
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = Assets::LoadTexture("player.png");
        AddComponent<CircleCollider>(0.5f);
    }

    // OnStart - перед первым OnUpdate. Аналог Start.
    void OnStart() override { /* cross-object setup */ }

    void OnFixedUpdate(float dt) override { /* физика, 50 Гц */ }
    void OnUpdate(float dt) override      { /* каждый кадр - логика, ввод, движение */ }
    void OnLateUpdate(float dt) override  { /* после ВСЕХ OnUpdate - camera, UI */ }
    // ПРИМЕЧАНИЕ: OnRender/OnPreRender удалены. Чтобы рисовать - создай
    // Renderer-subclass и AddComponent<MyRenderer>() (см. SpriteRenderer/
    // MeshRenderer/Canvas/ParticleSystem/Tilemap - все рисуют через Renderer).
    void OnDestroy() override             { /* финализация */ }

    // Физ-события (из PhysicsWorld::Step).
    void OnTriggerEnter(Collider* other) override {}
    void OnTriggerStay (Collider* other) override {}
    void OnTriggerExit (Collider* other) override {}
};
```

### Поля и API

```cpp
std::string name;
Transform   transform;     // local + world API (см. ниже)
// sortingLayer/sortingOrder теперь на Renderer (Unity-parity), НЕ на GameObject.

// Компоненты - сколько угодно одного типа (как в Unity), порядок добавления
T*  AddComponent<T>(args...)       // nullptr + ошибка в лог - если T запрещён вторым (см. ниже)
T*  GetComponent<T>()              // первый по порядку, с наследниками (dynamic_cast)
std::vector<T*> GetComponents<T>() // все

// Иерархия
void SetParent(GameObject* parent)          // nullptr = корневой
GameObject* GetParent() const
const std::vector<GameObject*>& GetChildren() const

// Управление жизнью
void   Destroy()                            // каскадно - + все дети; отложенный (см. ниже)
bool   IsAlive() const
Scene* GetScene() const
```

**Несколько компонентов одного типа** (Unity): два `AudioSource`, несколько
коллайдеров, две цепи `SpringBone` на одной кости. Порядок - порядок добавления
(`GetComponent` / `ForEachComponent` / порядок `OnUpdate` - детерминированы); добавить
соседа из `OnStart` / колбэка во время обхода безопасно; уничтожение - в обратном
порядке. Тип, которому второй экземпляр не имеет смысла, объявляет (аналог Unity
`[DisallowMultipleComponent]`, наследуется):
```cpp
class Body2D : public Component {
public:
    using DisallowMultipleComponent = Body2D;   // ни Body2D, ни наследник не встанет вторым
```
`AddComponent` такого типа к объекту, где уже есть он или его наследник, - `nullptr` +
ошибка в лог ("AddComponent<KinematicBody2D>: 'Player' already has Rigidbody2D -
Body2D and its subclasses are one per object"). В движке - один на объект: `Body2D`
(`Rigidbody2D` и `KinematicBody2D` - и друг с другом), `Camera`, `AudioListener`,
`Light`, `Animator`, `SpriteAnimator`, `RectTransform`, `ContentSizeFitter`,
`TilemapCollider`, `Selectable` (`Button` / `Toggle` / `Slider` / `Scrollbar`).
Рендереры, коллайдеры, `AudioSource`, `SpringBone(Collider)`, `Graphic` (`Image` + `Text`
на одном объекте) - без ограничения. **HARD BREAK (2026-11)**: второй `AddComponent<T>`
того же типа раньше молча заменял первый (уничтожал его) - теперь добавляет второй.

**Порядок рендера (Unity-parity tuple)** — Scene::Render собирает все `Renderer`
и `stable_sort`'ит по `(Renderer.sortingLayer, Renderer.sortingOrder, depthKey,
instantiate-index)`:
- `sortingLayer` (**Renderer**, int) - coarse bucket. Меньше = дальше. Живёт на
  Renderer (Unity-parity), НЕ на GameObject. Объект с несколькими рендерерами
  сортирует каждый независимо.
- `sortingOrder` (**Renderer**, int, default 0) - fine-grain внутри bucket'а.
- `depthKey` - per-camera, **camera-relative** (Unity-parity, по центру рендерера;
  НЕ сырой position.z). Режимы `BaseCamera::TransparencySortMode`:
  - `Default` - резолвится по проекции: Perspective-камера → Perspective, Ortho → Orthographic.
  - `Perspective` - дистанция от позиции камеры `|center - camPos|` (ближе = поверх).
  - `Orthographic` - проекция на взгляд `dot(center, forward)`. Для дефолтной
    ortho-камеры (forward=-Z) = ровно `center.z` (прежнее 2D-поведение).
  - `CustomAxis` - `dot(pos.xy, transparencySortAxis)`. Top-down RPG: axis = `{0, 1}`
    → объекты с большим Y рисуются СПЕРЕДИ (выше Y = ближе = поверх).
- instantiate-index (позиция владельца в сцене) - tiebreak: равные ключи
  сохраняют Instantiate-order.

**Destroy каскадный:** `Destroy()` на родителе помечает всех детей.

**Destroy отложенный, но для поиска - сразу.** Память и компоненты живут до конца
`Scene::Update` (`PurgeDestroyed`: OnDisable компонентов -> OnDestroy -> освобождение),
указатель до конца кадра не висит. Но для остальной сцены объекта уже нет:
- `IsAlive() == false`;
- `GetComponent` -> `nullptr`, `GetComponents` / `GetChildren` -> пусто; родитель его
  в `GetChildren()` сразу не отдаёт; `Scene::FindObjectsOfType` / `FindComponentsOfType`
  / `GetRootGameObjects`, физические запросы и события его не видят;
- его `OnUpdate` / `OnLateUpdate` / `OnFixedUpdate` (и у его Behaviour'ов) в этом кадре
  больше не зовутся;
- `transform` валиден до конца кадра (позиция для эффекта смерти), `GetParent()` - тоже;
- в собственном удалении (OnDisable / OnDestroy из `PurgeDestroyed`) объект свои
  компоненты видит - можно отписаться от соседей;
- `SetParent` под уничтоженного родителя уничтожает и ребёнка (как в Unity: Destroy
  забирает всех, кто окажется ребёнком к концу кадра); уничтоженный объект в детей
  нового родителя не попадает. Родитель живого объекта всегда жив.
```cpp
void Enemy::Die() {
    auto* sr = GetComponent<SpriteRenderer>();   // нужное после Destroy - берём ДО него
    Destroy();
    SpawnDeathFx(transform.position(), sr->color);
}
// Пуля держит указатель на врага, которого в этом кадре уже добил другой:
if (auto* hp = target->GetComponent<Health>()) hp->Damage(10);   // nullptr - второго убийства нет
```
**HARD BREAK (2026-11)**: раньше уничтоженный в кадре объект до конца кадра отдавал
компоненты и детей, находился поиском по сцене и тикал свои Behaviour'ы. Ошибки
компиляции нет - код, который зовёт `GetComponent` у себя ПОСЛЕ своего `Destroy()`,
теперь получает `nullptr` (берите компоненты до `Destroy()`). Тесты: EngineTests `Destroy`.

**PurgeDestroyed** корректно разрывает parent/child связи - никаких dangling pointers.

### WeakRef - ссылка на объект, который могут уничтожить (`Core/WeakRef.h`)

Голый `T*` на чужой объект висит после конца кадра, в котором объект уничтожили (память
освобождена, `ptr->IsAlive()` - уже чтение освобождённой памяти). Цель пули, преследуемый
игрок, выбранная кнопка - держи `WeakRef<T>` (как UE TWeakObjectPtr; в Unity
уничтоженный объект `== null`):
```cpp
WeakRef<Enemy> m_Target = enemy;                      // GameObject, Component и наследники
if (Enemy* e = m_Target.Get()) e->TakeDamage(10);     // nullptr сразу после Destroy()
if (m_Target) m_Target->Stun();
if (m_Target == other) ...                            // по объекту; уничтоженный == nullptr
WeakRef<GameObject> any = m_Target;                   // Derived -> Base
```
- Пустая сразу после `Destroy()` (как `GetComponent` и поиск по сцене), после освобождения
  памяти, после удаления без `Destroy` (`Scene::Clear`, смена сцены, деструктор объекта вне
  сцены). Компонент - вместе со своим объектом; ссылка, взятая после `Destroy()`, сразу пустая.
- Под капотом - флаг жизни `ObjectLifetime` (`Core/ObjectLifetime.h`), который переживает
  объект: `GameObject::Lifetime()` / `Component::Lifetime()` отдают
  `std::shared_ptr<const ObjectLifetime>`, `Destroy()` и деструктор его сбрасывают. Флаг
  заводится при первом запросе (объекты без ссылок ничего не платят). Его же держат
  `Action` (методы уничтоженных объектов не вызываются), твины и последовательности
  (уничтоженный владелец - kill), `EventSystem` и `Navigation`, кости `SkinnedMeshRenderer`,
  коллайдеры / `ignore` / звенья `SpringBone`, камера-двойник `PlanarReflection`.
- T в объявлении поля может быть неполным типом.
- Тесты: EngineTests `Lifetime`.

---

## Action - делегаты как в C# (`Core/Action.h`)

`Action<Args...>` - System.Action / Action<T1> / Action<T1, T2>...: список обработчиков
(функции, методы объектов, лямбды), вызывается одной строкой. Без параметров - `Action<>`
(в C++ шаблон без `<>` не пишется).

```cpp
class Player : public GameObject {
public:
    Action<>          onDeath;             // C# Action
    Action<int>       onDamage;            // C# Action<int>
    Action<int, Vec2> onHit;               // C# Action<int, Vector2>
    void TakeDamage(int d) { onDamage(d); if ((m_Hp -= d) <= 0) onDeath(); }
};

player->onDamage += &PlaySound;                        // функция / статический метод
player->onDamage += { this, &HealthBar::OnDamage };    // метод объекта (C#: += bar.OnDamage)
player->onDamage += [this](int d) { Shake(d); };       // лямбда / функтор
player->onDamage -= { this, &HealthBar::OnDamage };    // снять (последнее вхождение)
player->onDamage.Invoke(10);                           // или onDamage(10)
if (player->onDamage) { ... }                          // есть подписчики (C#: != null)
player->onDamage = nullptr;                            // снять всех; = &F - заменить одним
Action<int> both = a + b;  a -= b;                     // список целиком (C# Combine / Remove)
```
- Обработчик - всё, что вызывается с аргументами делегата (`void f(int)`, `void f(const int&)`,
  const-метод const-объекта, метод базового класса); результат отбрасывается; не та
  сигнатура - ошибка компиляции. `Action<const T&>` передаёт без копий, `Action<T&>` -
  обработчики меняют переменную вызывающего; `Action<T&&>` запрещён.
- Снятие по равенству (C# Delegate.Remove): функция - адрес, метод - объект + метод,
  лямбда - тот же экземпляр делегата (`Action<> h = [] {}; ev += h; ev -= h;`; новая лямбда
  в `-=` ничего не снимет). `==` - те же обработчики в том же порядке; `Count()`.
- Копия дешёвая (общий неизменяемый список): копия не видит последующих подписок, как в C#.
- Во время вызова: добавленный обработчик в этот вызов не попадает; снятый (или после
  `= nullptr` / замены), до которого не дошла очередь, не вызывается (в C# вызвался бы).
  Обработчик может снять себя и вызвать делегат рекурсивно. Пустой делегат - вызов ничего не
  делает (без NullReferenceException).
- **Время жизни**: метод объекта сцены (GameObject, Component и наследники) защищён флагом
  жизни (см. WeakRef): после `Destroy()` объекта не вызывается - и в этом кадре, и после
  освобождения памяти, даже без отписки (`Count` / `bool` / `==` его не считают, запись
  уходит при следующем `+=` / `-=`). Отписываться всё равно правильно - как в Unity,
  подписка в `OnEnable`, отписка в `OnDisable` (Behaviour: приходит и при SetEnabled(false), и
  при удалении). Лямбды и методы прочих объектов не отслеживаются: лямбда с `this`
  компонента переживёт компонент - бери метод `{ this, &T::M }`. Удалять сам делегат из его
  обработчика нельзя (делегат на объекте сцены - можно: память живёт до конца кадра).
- Один поток: подписка и вызов одновременно из разных потоков - гонка.
- Тесты: EngineTests `Action`, `Lifetime`.

---

## Transform - Unity-style (Vec3 + Quat + Vec3, full 3D)

`GameObject::transform` - класс `Fire2D::Transform`. **Полный 3D, Unity-parity**:
Vec3 position + Quat rotation + Vec3 scale. Hierarchy-композиция через quat-
multiply (`world.rot = parent.world.rot * local.rot`). 2D-сцены работают
идентично прежнему (Z-axis Quat == 2D angle), sprite/physics/animation
получают float Z через `Rotation2D()` helper - бит-точно для pure-Z rotation.

```cpp
class Transform : public ITransform {
public:
    // Локальные поля (Unity transform.localPosition/localRotation/localScale)
    Vec3  localPosition = { 0, 0, 0 };
    Quat  localRotation = Quat::Identity();   // 3D, через Quat
    Vec3  localScale    = { 1, 1, 1 };

    // Мировые getters (ITransform контракт)
    Vec3  position() const;          // implicit Vec3->Vec2 slice ОК
    Quat  rotation() const;          // Quat composed по цепочке parent->this
    Vec3  scale()    const;

    // Мировые setters
    void SetPosition(Vec3 world);    // ПОЛНАЯ перезапись XYZ
    void SetPosition(Vec2 world);    // overload: XY перезаписывает, Z preserves
    void SetRotation(Quat world);    // 3D Quat
    void SetZ(float z); float Z() const;

    // --- Local-frame helpers (parent НЕ участвует) ---
    float LocalRotation2D() const;   // local Z-axis angle, бит-точно
    void  SetLocalRotation2D(float local);
    Vec3 localEulerAngles() const;            // DEGREES, XYZ
    void SetLocalEulerAngles(Vec3 deg);
};

// ITransform базовые helpers (работают и на Transform, и на RectTransform):
//   float Rotation2D()         // world Z-axis Euler (radians)
//   void  SetRotation2D(float) // world Z-axis Euler (radians)
//   Vec3  eulerAngles()        // DEGREES, XYZ-intrinsic
//   void  SetEulerAngles(Vec3) // DEGREES
//   Vec3  forward()/right()/up()   // RH-convention (-Z forward, +X right, +Y up)
```

**SpriteBatch / физика / Tween / Image** всегда работают через `Rotation2D()` -
получают float Z-angle, никаких изменений в существующем 2D-коде.

**RectTransform** (UI) тоже Quat-based (Unity-parity): `Quat localRotation`,
`Math::Quat rotation()`, `SetRotation(Quat)`. Удобный `Rotation2D()` через base
helper - для типичного 2D UI (логотип крутится, кнопка hover-tilt и т.п.).

**Правило выбора:**
- Работаешь в parent-относительной системе → `localPosition`
- Работаешь в мире → `position()` / `SetPosition()`
- Sort-axis (Unity-parity) → `SetZ(z)` / `Z()` shortcuts, либо `SetPosition(Vec3{x,y,z})`
- Корневой объект (нет parent) - local == world

**Vec2/Vec3 API (важно знать)**:
- `SetPosition({x, y})` brace-init → Vec2 overload → preserves z. Lock-in tested.
- `SetPosition({x, y, z})` brace-init → Vec3 overload → full overwrite.
- `SetPosition(myVec2)` (typed) → Vec2 overload → preserves z.
- `SetPosition(myVec3)` (typed) → Vec3 overload → full overwrite.
- **`Vec3{x, y}` 2-арг brace-init НЕ работает** (нет default'а на z). Пиши
  `Vec3{x, y, 0}` явно. Vec3(Vec2, z=0) ctor - **explicit** (`Vec3 v{myVec2}`).
- **`Vec2(float s)` broadcast - explicit** (`Vec2 v(5)` ok, `Vec2 v = 5` ошибка).
  Это намеренно: иначе SetPosition({x, y}) был бы двусмысленным.
- **Vec2(Vec3) slice - implicit** (физика по-прежнему пишет `Vec2 pos = transform.position()`,
  z silently dropped). Это семантически корректно: физика - 2D by design.

**Пример:**

```cpp
// 2D-движение игрока в мире - SetPosition(Vec2) preserves z
transform.SetPosition(transform.position() + dir.Normalized() * speed * dt);
// (position() -> Vec3, неявно slice'нется в Vec2 на + dir, потом обратно
//  через SetPosition(Vec2) overload который preserves z)

// Sort-axis для UI-overlay - игрок над врагами в same sortingLayer
transform.SetZ(0.1f);

// Дочерний "ствол" впереди игрока - локально от Player'а
child->SetParent(player);
child->transform.localPosition = { 0.7f, 0.0f, 0.0f };

// Top-down RPG: персонаж за деревом по Y
cam->transparencySortMode = BaseCamera::TransparencySortMode::CustomAxis;
cam->transparencySortAxis = { 0, 1 };
// Теперь объекты с большим world.y рисуются СПЕРЕДИ автоматически.
```

Математика (TRS-композиция без матриц, ~8 FLOP на уровень иерархии).
Z в hierarchy аддитивна (`world.z = parent.world.z + local.z`), без вращения.
Scale Z мультипликативна.

---

## Компоненты

### SpriteRenderer

```cpp
auto* sr = AddComponent<SpriteRenderer>();
sr->texture = Assets::LoadTexture("enemy.png");
sr->size    = { 1, 1 };
sr->origin  = { 0.5f, 0.5f };
sr->color   = { 1, 1, 1, 1 };
sr->uvRect  = { 0, 0, 1, 1 };
sr->flipX   = false;     // runtime mirror - Unity-style, свапает UV.x на draw
sr->flipY   = false;     // ... UV.y. Не трогает texture, без side-effects.
sr->sortingLayer = 0;    // Renderer-поле (Unity-parity). Coarse bucket в сорте.
sr->sortingOrder = 0;    // Unity-parity fine-grain sort внутри sortingLayer'а.
                         // Полный sort-key: (Renderer.sortingLayer, sortingOrder,
                         // depthKey - camera-relative по transparencySortMode).

// 3D rotation - через transform.rotation() (Quat, Unity-parity); SpriteBatch
// применяет полный Quat к каждому corner через Quat * Vec3 (CPU-side).
sr->perspectiveStrength = 0.0f;  // 0 (ДЕФОЛТ) = НАСТОЯЩАЯ world-space геометрия:
                                 // углы строятся в мире (pos + Quat*offset, реальный
                                 // per-vertex Z), foreshorten даёт сама камера -
                                 // нужна ПЕРСПЕКТИВНАЯ камера (под ortho большие
                                 // rotated-квады клипаются |z|>1). >0 = legacy ortho
                                 // fake-divide (screen-space card-flip). UI Image
                                 // дефолтит 1.0 (UI всегда ortho/screen-space).

// Кастомный материал (Unity SpriteRenderer.material). null = встроенный Sprite-
// шейдер (поведение не меняется). См. ниже.
sr->material = myMat;

sr->enabled = true;
```

`flipX/flipY` - типично для facing-direction: `sr->flipX = (velocity.x < 0)`.
`Image::flipX/flipY` работает идентично для UI.

**Кастомный материал (`sr->material`, Unity SpriteRenderer.material).** По умолчанию
`null` → встроенный Sprite-шейдер (текущее поведение). Назначь свой `Material` -
спрайт рендерится им, оставаясь в общем SpriteBatch:
```cpp
auto mat = std::make_shared<Graphics::Material>(Assets::LoadShader("fres://MySprite"));
mat->SetFloat("_MyParam", 1.0f);   // game ставит свои uniform'ы
sr->material = mat;
```
- **Стандартный sprite vertex-layout** (`pos`/`uv`/`color` = Vertex) - VS шейдера
  объявляет `POSITION`/`TEXCOORD0`/`COLOR`. Движок ставит built-in'ы (u_ViewProj,
  u_Time, ...) и текстуру спрайта в `_MainTex` (объяви Texture2D `_MainTex`).
- **`a_Pos` (POSITION) = WORLD-позиция** (батч строит world-space quad'ы) - VS может
  прокинуть её варьингом, чтобы FS сравнил `world.y` с волнистой поверхностью и т.п.
  (per-sprite вода без post-fx). a_Pos world-space на pure-Z rotation fast-path;
  с general 3D Quat (X/Y components) - спроецирован perspective-divide'ом.
- `color`/`flipX`/`flipY`/`origin`/`uvRect` продолжают работать (формируют
  геометрию/uv/vertex-color независимо от материала).
- **`_MainTex` engine-driven** каждый кадр (текстура спрайта, strong-ref) - не
  задавай вручную; общий sprite-материал пинит последнюю отрисованную текстуру.
- **Batch-break на смене материала** (flush-key наряду с текстурой/occluder) -
  отдельный draw call. Для единичных спецспрайтов это норма; не делай КАЖДЫЙ спрайт
  с уникальным материалом (потеряешь батчинг).
- Демо: `demos/SpriteMaterialDemo` (SpriteWave.shader - подводный тинт по world.y +
  u_Time; клавиша 1 - A/B custom vs built-in).

**Full 3D Quat rendering.** SpriteBatch::Draw применяет `transform.rotation()`
(Quat) к каждому corner через `Quat * Vec3` - один CPU-side путь для любой
ориентации, ничего не надо менять в шейдерах. Два fast path'а:
- **Identity Quat** (default) - cos/sin из quat-компонент (`c = w²-z²`, `sn = 2wz`)
  дают `c=1, sn=0` → чистый translate.
- **Pure-Z Quat** (любая 2D-rotation: `SetRotation2D`, `SetLocalRotation2D`) -
  те же формулы дают честные cos/sin без std::cos/sin вообще. **Чище и быстрее**
  старого pseudo-3D пути для 2D-сцен.
- **General 3D Quat** (X/Y components ≠ 0) - дефолт (`perspectiveStrength=0`):
  НАСТОЯЩАЯ world-space геометрия (`corner = pos + Quat*offset`, реальный
  per-vertex Z), foreshorten даёт сама камера (нужна ПЕРСПЕКТИВНАЯ; под ortho
  большие rotated-квады клипаются |z|>1). `ps>0` - legacy CPU fake-divide
  `1/(1 + rotated.z * ps)` (screen-space card-flip под ortho; дефолт UI Image).

```cpp
// 2D player aim (Z-axis) - идиоматично через 2D-helper
transform.SetRotation2D(angleRad);

// Coin spin - Y-axis (Unity-parity AngleAxis в degrees)
transform.SetRotation(Quat::AngleAxis(Time::Now() * 240, Vec3{0, 1, 0}));
// На yaw=180° спрайт показывает заднюю сторону. Для разных лиц карты -
// game-code меняет texture на yaw mod 360 между [90, 270].

// Boss leans toward camera (X-axis tilt + Z-axis roll композиция)
const float tilt = Mathf::Sin(Time::Now() * 2.0f) * 0.3f;
transform.SetRotation(Quat::AngleAxis(tilt * Mathf::Rad2Deg, Vec3{1,0,0}));

// Card flip с Tween - через Slerp между двумя Quat
transform.SetRotation(Quat::Identity());
Tween::Rotation(*go, Quat::Euler(0, 180, 0), 0.4f).SetEase(Easing::OutBack);
```

**Image (UI)** через `RectTransform::rotation()` - идентичный full-Quat API
(Unity-parity, RectTransform держит Quat). Меню-animation'ы:
`rt->SetRotation(Quat::Euler(0, 90, 0))` для card-flip-tab effects.

Размер на экране = `sr->size * transform.scale()` (world).

### Camera

```cpp
// Создание одной строкой (в Scene::OnLoad): новый GameObject + камера + MakeMain.
auto* cam = Camera::CreateOrthographic(*this, 20.0f);              // 2D: по высоте видно 20 ед.
auto* cam = Camera::CreatePerspective(*this, 60.0f, 0.1f, 500.0f); // 3D: fov в ГРАДУСАХ, near/far
// Камера на своём объекте / вторая камера (мини-карта): AddComponent<Camera>()
// + SetOrthographic/SetPerspective (фабрики делают камеру главной).

// Поза - ОДНА на оба режима, как у Transform: Vec3 позиция + Quat поворот
// (Identity смотрит вдоль -Z, верх +Y). Компонент Camera берёт её из transform
// своего GameObject'а (Unity-parity): двигай объект (transform, Tween, родитель)
// или методы ниже - они пишут в тот же transform.
cam->SetPosition({ 5, 3 });                           // xy, z не трогается
cam->SetPosition({ 0, 5, 10 }).LookAt({ 0, 0, 0 });   // встать и смотреть на точку
cam->SetRotation2D(0.3f);                             // 2D-поворот вокруг Z (радианы)
Vec3 p = cam->Position();  Quat q = cam->Rotation();  float a = cam->Rotation2D();
Vec3 f = cam->Forward();   // + Up(), Right()
cam->gameObject->SetParent(player);                   // камера следует за игроком
cam->gameObject->transform.localPosition = { 0, 1, 10 };

// Проекция (методы BaseCamera, цепочкой):
cam->SetOrthographic(20.0f);                          // 2D-режим + высота обзора
cam->SetPerspective(60.0f, 0.1f, 500.0f);             // 3D-режим, fov в градусах
cam->SetFieldOfView(45.0f);                           // fov в градусах; FieldOfView() - чтение
cam->zoom = 2.0f;                                     // ortho: > 1 - ближе
// Ortho видит глубину [z камеры - farClipPlane, z камеры + farClipPlane] -
// симметрично вокруг себя, nearClipPlane не участвует: 2D-камере НЕ нужен
// отступ по z (AddComponent<Camera>() на объекте в (0,0,0) видит контент на z=0).

// Render-sort tuple #3 (depthKey) per-camera - camera-relative (Unity-parity):
cam->transparencySortMode = BaseCamera::TransparencySortMode::Default;
                                          // Default: Perspective-cam→дистанция от камеры,
                                          //          Ortho→проекция на взгляд (forward)
                                          // Perspective / Orthographic / CustomAxis - явно
cam->transparencySortAxis = { 0, 1 };     // top-down RPG (CustomAxis): высокий Y = передний план

Vec2 world = cam->ScreenToWorld(Input::MousePosition());   // 2D-плоскостная сокращёнка
Rect bounds = cam->VisibleWorldBounds();
Math::Frustum f = cam->ViewFrustum();     // пирамида видимости (любая проекция): f.Intersects(bounds)
cam->frustumCulling = true;               // дефолт: рендереры вне кадра не рисуются (см. Frustum culling)
cam->allowHDR = true;                     // HDR-кадр (RGBA16F); тонмаппер, bloom, AO - объёмы (см. "Volume-система")

// Vec3-версии (Unity ScreenToWorldPoint / WorldToScreenPoint) - полный 3D,
// работают в ortho И perspective; z = ДИСТАНЦИЯ от камеры в мировых единицах
// вдоль forward:
Vec3 scr = cam->WorldToScreen(Vec3{worldPos});             // x,y = пиксели (Y-вниз), z = дистанция
Vec3 wp  = cam->ScreenToWorld(Vec3{mouse.x, mouse.y, 5});  // точка под курсором в 5 ед. от камеры
// Vec2-перегрузки остаются 2D-сокращёнкой (ortho-плоскость); под perspective
// бери Vec3-версии. Для picking'а (3D-ray) - cam->RayFromScreen (см. ниже).
```

`Camera` = `Component + Graphics::BaseCamera` (множественное наследование), весь BaseCamera API доступен напрямую.

### Perspective camera (Phase 1 — 3D-ready)

`BaseCamera` (low-level класс камеры; компонент `Fire2D::Camera` его
наследует) поддерживает оба projection-режима. Для real-3D / voxel:

```cpp
auto* cam = Camera::CreatePerspective(*this, 60.0f, 0.1f, 1000.0f);  // fov в градусах
cam->SetPosition({ 0, 5, 10 }).LookAt({ 0, 0, 0 });

// То же полями (так их и пишут помощники):
cam->projectionType = BaseCamera::ProjectionType::Perspective;
cam->fov           = 60.0f * Mathf::Deg2Rad;  // поле - в радианах
cam->nearClipPlane = 0.1f;                // имена/семантика как в Unity Camera
cam->farClipPlane  = 1000.0f;
cam->SetPosition({ 0, 0, 10 });           // поза общая с 2D (у компонента - transform)
cam->SetRotation(Quat::LookRotation({ 0, 0, -1 }));   // = Identity: вдоль -Z

// Picking (3D ray из камеры через mouse) - perspective-aware:
BaseCamera::Ray r = cam->RayFromScreen(Input::MousePosition());
// auto hit = Voxel::Raycast(r.origin, r.direction, maxDist);
```

`Projection() / ScreenToWorld()` ветвятся по `projectionType`; `View()` - одна
формула для обоих режимов (базис поворота + позиция: для поворота вокруг Z -
прежняя 2D-матрица, для 3D - `Mat4::LookAt`). Perspective - `Mat4::Perspective`,
`InverseViewProjection` через `Mat4::Inverse`. `Quat::LookRotation(forward, up)` -
поворот "смотреть туда" в соглашении движка (Identity = -Z).

**HARD BREAK (2026-11)**: поля `position` (Vec2), `rotation` (float),
`position3D`, `forward`, `up` УДАЛЕНЫ - были две позиции и две ориентации для
2D и 3D. Миграция: `cam->position = p` → `cam->SetPosition(p)`, чтение →
`Vec2(cam->Position())`; `cam->rotation` → `SetRotation2D/Rotation2D`;
`position3D/forward/up` → `SetPosition/LookAt/SetRotation`, `Forward()/Up()`.
Компонент Camera теперь двигается своим transform'ом. Ortho-глубина
симметрична вокруг камеры (Z-строка проекции `-1/far, 0`). Ошибки - громкие
(компиляция), не тихие.

**Clip-конвенция backend-driven (не GL-хардкод).** NDC-глубину выбирает
бэкенд через `RHI::IRenderDevice::ClipSpaceDepthZeroToOne()` (зеркало
`IsYFlipped()`): GL/GLES → `false` ([-1,1]); будущие D3D/Vulkan/Metal →
`true` ([0,1]). `BaseCamera::Projection()` прокидывает это в `Mat4::Ortho/
Perspective(..., bool zeroToOne)`, `RayFromScreen` берёт near-NDC по той же
конвенции. На GL всё БАЙТ-идентично прежнему - 2-й GPU-бэкенд не требует
правок камеры или Math-слоя. (`Mat4::Ortho/Perspective` остаются чистыми:
получают `bool` сверху, про RHI не знают.)

---

## Физика - **Flint**

Физический движок Fire2D носит имя **Flint** (кремень: камень - твёрдые
тела и тайлы; искры от удара - контакты). Это имя для информации о
движке/доков - в коде остаются `PhysicsWorld`, `Physics::` и т.д.

### Колайдеры

```cpp
AddComponent<CircleCollider>(0.5f);                 // radius
AddComponent<BoxCollider>(Vec2{1, 2});              // OBB - transform.rotation учитывается
                                                    // (наклонные платформы/скалы)
AddComponent<CapsuleCollider>(0.25f, 0.6f);         // radius, halfHeight (vertical pill)

auto* col = AddComponent<CircleCollider>(0.3f);
col->isTrigger = true;
col->offset    = { 0, -0.1f };                      // локальный offset от transform
```

**CapsuleCollider** - вертикальная "таблетка" для platformer-персонажей.
Скруглённые концы решают "AABB цепляется за угол тайла". halfHeight включает
caps; halfHeight <= radius → ведёт себя как круг радиуса radius (Unity
semantics). v1: только vertical orientation, без rotation.

**TilemapCollider** - представляет solid-тайлы Tilemap'а в PhysicsWorld
(Unity TilemapCollider2D). Добавляется НА сам Tilemap:
```cpp
auto* map = Instantiate<Tilemap>(ts);
map->AddComponent<TilemapCollider>();
// Теперь тайлы видны Physics::SweepAABB/SweepCapsule, KinematicBody2D,
// Overlap*-запросам, Raycast/RaycastAll (grid-DDA, включая slope-клинья)
// и Rigidbody2D-телам (Step narrowphase: мяч катится по склону, ящик
// лежит на полу и скользит через швы без зацепов; useCCD-bullets
// останавливаются об тайловые стены - ray-based TOI). One-way
// (jump-through) платформы через TileDef::oneWay (см. секцию ниже).
// Луч изнутри solid'а блокируется на t=0 (LOS semantics). RaycastAll
// отдаёт ОДИН hit на tilemap (ближайший) - Unity semantics.
// TilemapCollider с isTrigger=true фаерит OnTrigger* для ЛЮБЫХ колайдеров
// (включая kinematic-игрока без RB) - тайловые зоны-триггеры.
```
Внутри: `ICompositeCollider` интерфейс (Physics-модуль не знает про Tilemap),
per-tile contact manifolds с internal-edge filtering (Box2D "ghost
collisions" фикс - стыки соседних тайлов не дают фантомных диагональных
push'ей).

**Collider base:**
```cpp
bool isTrigger = true;
Vec2 offset    = { 0, 0 };
virtual Rect GetBounds() const;                     // world AABB
Vec2 WorldCenter() const;                           // с учётом поворота
```

### События

```cpp
// На GameObject (переопределяй в наследниках):
void OnTriggerEnter(Collider* other) override {
    if (auto* e = dynamic_cast<Enemy*>(other->gameObject))
        e->Destroy();
}
void OnTriggerStay(Collider* other) override {}
void OnTriggerExit(Collider* other) override {}
```

Фаерятся `PhysicsWorld::Step()` в `Scene::FixedUpdate` после пользовательских `OnFixedUpdate`. В v1 фаерятся для всех пересечений (независимо от `isTrigger`).

### Queries - `Fire2D::Physics::` namespace

```cpp
// Ближайший hit
auto hit = Physics::Raycast(origin, dir, 50.0f);
if (hit) {
    hit.gameObject->Destroy();
    // hit.collider / hit.point / hit.normal / hit.distance
}

// Все hits, отсортированные по distance
auto hits = Physics::RaycastAll(origin, dir, 50.0f);
for (auto& h : hits) h.gameObject->Destroy();       // пробивной лазер

// Type-filter (Unity-style, фильтрует колайдеры чей gameObject - T)
auto hit = Physics::Raycast<Enemy>(origin, dir, 50.0f);

// По компоненту - T-Component: "колайдер, у чьего gameObject есть Rigidbody"
auto hit = Physics::Raycast<Rigidbody>(origin, dir);

// Overlap-запросы
auto list = Physics::OverlapCircle(center, radius);
auto list = Physics::OverlapBox(center, size);
```

**`RaycastHit::As<T>()`** - удобный dyn_cast:

```cpp
if (auto* enemy = hit.As<Enemy>()) enemy->TakeDamage();
```

**Кастомный предикат (для layer-masking или сложной фильтрации):**

```cpp
Physics::Current()->RaycastWhere(origin, dir, 50.0f, true,
    [this](Collider* c) { return c->gameObject != this; });
```

### "Попал в себя"

Unity решает через layerMask. У нас пока нет layers - два обходных пути:
1. `Raycast<Enemy>` - отфильтровать по типу
2. Offset: `origin = myPos + dir * myRadius` - сдвинуть старт за свой коллайдер

### Broadphase

`PhysicsWorld` использует uniform-grid broadphase ([Physics/UniformGrid.h](fire2dengine/include/Fire2D/Physics/UniformGrid.h))
- spatial hash из cells, в которые вставляются AABB колайдеров. Cell size
по умолчанию авто-пересчитывается раз в 60 кадров по среднему максимальному
side AABB × 2 (типичный коллайдер попадает в 1-4 cells).

```cpp
auto& phys = scene.GetPhysics();
phys.SetBroadphaseCellSize(1.5f);  // фиксированный, отключает auto
phys.BroadphaseCellSize();         // текущий
phys.IsBroadphaseAutoSized();      // bool
phys.BroadphaseCellCount();        // сколько cells занято - для профайла
```

Когда фиксировать вручную: если игра имеет известный профиль (платформер с
тайлами 1×1, шутер с большими врагами 3×3), фикс может быть точнее чем auto.
Если объекты сильно разного размера (большой босс + куча мелких пуль) -
рассмотри отдельный bucket для крупных в будущем.

`Step()` пересобирает grid каждый тик (объекты двигаются). `OverlapCircle/Box`
тоже пересобирает grid (чтобы query отражал актуальные позиции, не stale
последнего Step). Cost = старого O(N) проходка; win появляется когда query
покрывает малую часть мира.

`Raycast` по ОБЫЧНЫМ колайдерам пока **не** использует broadphase-grid -
O(N) проходка (DDA по cells в TODO; для сцен в сотни-тысячи колайдеров
это узкое место). Тайлмапа лучом уже обходится по grid-DDA
(Tilemap::RaycastGrid) - O(длина луча в клетках).

### Rigidbody2D + collision response

`Rigidbody2D` - физический тело-компонент. Без него collider считается
**static** (участвует в triggers и блокирует dynamic-тела, но сам не двигается).

```cpp
auto* col = AddComponent<CircleCollider>(0.5f);
col->isTrigger = false;            // false = solid collision (default true!)
col->friction  = 0.4f;             // surface friction (Coulomb), default 0.4
auto* rb = AddComponent<Rigidbody2D>();
rb->mass        = 1.0f;
rb->restitution = 0.85f;           // 0 = inelastic, 1 = perfectly elastic
rb->linearDrag  = 0.05f;
rb->angularDrag = 0.05f;           // затухание вращения
rb->gravity     = { 0, -9.81f };
rb->useGravity  = true;
rb->isKinematic = false;
// inertia = 0 → auto-compute (½mr² для Circle, m(w²+h²)/12 для Box) на 1-м Step.

rb->ApplyForce  ({ 10, 0 });                     // в центр масс
rb->ApplyTorque (5.0f);                          // вращающий момент (rad/s²·I)
rb->ApplyImpulse({ 0, 5 });                      // мгновенный, в центр
rb->ApplyImpulseAt({ 0, 5 }, worldHitPoint);     // off-center → linear + torque
```

**PhysicsWorld::Step(dt) flow:**
1. Integrate для каждого Rigidbody2D (semi-implicit Euler):
   - Linear: `v += a*dt; pos += v*dt; v *= (1 - linearDrag*dt)`
   - Angular: `ω += (τ/I)*dt; rot += ω*dt; ω *= (1 - angularDrag*dt)`
2. Broadphase rebuild + narrowphase → `Contact` (normal/penetration/point)
3. Resolve solid contacts:
   - Position correction (Baumgarte 80%, slop 0.01)
   - Normal velocity impulse с угловым вкладом:
     `vrel = (vB + ωB×rB) - (vA + ωA×rA)`
     `jn = -(1+e)*vn / (1/mA + 1/mB + (rA×n)²/IA + (rB×n)²/IB)`
   - Tangent friction impulse (Coulomb cone):
     `μ = sqrt(μA * μB)` (Collider::friction)
     `jt = -vt / (1/mA + 1/mB + (rA×t)²/IA + (rB×t)²/IB)`,
     clamped `|jt| ≤ μ*|jn|`
   - Применяются и линейно, и как torque через `cross_2d(r, J) / I`
4. Dispatch events: OnTrigger* для trigger-пар, OnCollision* для resolve-пар

**Event semantics (Unity-like):**

| isTrigger A | isTrigger B | RB on A | RB on B | Поведение |
|---|---|---|---|---|
| true | * | * | * | OnTrigger* events, без resolve |
| * | true | * | * | OnTrigger* events, без resolve |
| false | false | yes | * | OnCollision* + physics resolve |
| false | false | * | yes | OnCollision* + physics resolve |
| false | false | no | no | silent (только raycast'ы видят) |

**Restitution rule:** если у обоих есть RB - `min(eA, eB)`; если только у
одного (ball-vs-static-wall) - берётся его e (НЕ min с нулём от static!).

**Friction rule:** combined `μ = sqrt(μA * μB)` - оба коллайдера несут
поле `friction`. Static collider (без RB) тоже имеет friction = 0.4 default,
поэтому ball-vs-wall имеет нормальное трение. Установи `friction = 0` на
любой стороне чтобы выключить трение в этой паре (например, ice).

**Inertia:** `Rigidbody2D::inertia = 0` - sentinel "auto-compute". На первом
Step PhysicsWorld вызывает `RecomputeInertia()` который читает sibling
CircleCollider (½mr²) или BoxCollider (m(w²+h²)/12). Composite-тела
(несколько colliders) требуют ручного задания inertia.

`OnCollisionEnter(other, Contact)` получает контакт с normal/penetration/point.
`OnCollisionStay/Exit` - только collider counterpart.

**В v1.1 НЕ реализовано:** joints/constraints, CCD, polygon-colliders
(только circle/box), sleeping bodies, sub-stepping, layer masks. Без них
работают: платформеры с kinematic-player'ом, bouncy balls, НЕВЫСОКИЕ
стеки ящиков (см. ниже), разлёт обломков, off-center удары с вращением.

**Ограничение стекинга (TODO, выявлено 2026-06-14):** solver держит
стабильно только стек **≈3 ящика**. N=4 уплывает вбок, N>=5 коллапсируют
(гравитация не пробивается импульсом по цепочке контактов за 8 velocity-
итераций → равномерное проседание → опрокидывание; warm-start по коду
корректен, но на высоких стеках неэффективен). Для высоких стеков нужен
block-solver (box-box LCP) либо TGS/sub-stepping а-ля Box2D v3, ИЛИ
дешёвый замер с поднятием итераций. Приёмочный тест (10-ящичная башня:
no drift / no collapse / settled / stable-over-time) написан и отложен -
вернуться отдельной задачей. См. память fire2d-stack-stability.

`demos/PhysicsDemo` - шарики + boxes падают и сталкиваются. LMB = spawn ball,
RMB = spawn box, R = reset. Boxes наглядно показывают angular dynamics
(вращаются от off-center hits + тормозят на полу friction'ом).

### SweepAABB - kinematic move-and-collide против physics colliders

Для no-Tilemap workflow'а (polygon-chain terrain, Sonic-style склоны и т.п.):

```cpp
auto hit = Physics::SweepAABB(center, halfSize, delta);
// или с filter:
auto hit = world->SweepAABBWhere(center, halfSize, delta,
    [](Collider* c) { return c->gameObject->layer == kTerrainLayer; });

if (hit.hit) {
    transform.SetPosition(hit.position);    // already resolved
    if (hit.grounded) { /* стою на surface */ }
    if (hit.hitWall)  { velocity.x = 0; }
    Vec2 surfaceNormal = hit.normal;        // указывает В тело (away from surface)
}
```

Алгоритм - iterative position-based depenetration с manifold-level resolution:
1. Двигаем AABB на delta → target position.
2. Broadphase: spatial-hash query вокруг path AABB.
3. Для каждого candidate: `AABBVsColliderContact` narrowphase → 0..2 `Contact`-ов
   (face-on-face SAT может вернуть 2 точки с тем же normal'ом + pen'ом).
4. **На пару (self, candidate) push'аем ОДИН раз по max-pen контакту** -
   нельзя суммировать per-contact push'ы (face-face SAT дал бы 2× over-correct'у
   → джиттер игрока на полу). Это manifold-level constraint resolution.
5. Аккумулируем grounded/ceiling/wall флаги от ВСЕХ контактов (а не только
   primary). Player может одновременно стоять на полу + касаться стены.
6. Повторяем до 4 итераций - на след. iter новые pen считаются по текущей
   position'е.

**Не CCD** - port'аем порядок "сначала двинули, потом резолвим". Для kinematic
тел медленнее `halfSize*4` за кадр - достаточно. Для очень быстрых (>200 px/frame)
caller'у нужен sub-stepping (бить delta на chunks по halfSize).

Поддерживает все типы коллайдеров: BoxCollider (OBB-OBB SAT), CircleCollider
(circle-OBB), PolygonCollider (poly-poly SAT с Sutherland-Hodgman clip),
TilemapCollider (per-tile контакты, internal-edge filtered).
Триггеры по умолчанию пропускаются (`hitTriggers = false`).

### SweepCapsule - kinematic capsule против physics colliders

Vertical-capsule вариант SweepAABB - для platformer-персонажей со скруглённой
подошвой (corner-climb, стабильное стояние на краю уступа):

```cpp
// Последний параметр groundSnap (после ignore/hitTriggers, default 0) -
// floor snap при спуске.
auto hit = Physics::SweepCapsule(center, radius, halfHeight, delta,
                                 /*ignore=*/nullptr, /*hitTriggers=*/false,
                                 /*groundSnap=*/0.4f);
transform.SetPosition(hit.position);
if (hit.hitWall)                 velocity.x = 0;
if (hit.grounded || hit.ceiling) velocity.y = 0;
```

Resolve-семантика (общая с `Tilemap::MoveCapsule`, отлажена численно):
- **Sub-stepping**: |delta| нарезается на шаги <= 0.9*radius (до 8) -
  защита от push-through тонких стен на высокой скорости.
- **Floor-вертикализация**: steep-Y contact (|ny| >= cos45°) push'ится чисто
  вертикально с точной corner-сепарацией - стоять на краю уступа можно пока
  свисание <= radius*cos45°, без дрожи и сползания.
- **Phase-scoped flags**: hitWall только из X-фазы, grounded/ceiling только
  из Y-фазы (X-graze угла mid-jump не убивает прыжок).
- **hitWall** = push почти чисто горизонтальный (face contact любого
  sub-shape). Диагональные exposed-corner контакты = corner climb, не стена.
- **Jam-detection**: тело зажато (тоннель уже капсулы) - без вибрации.
- **Ground probe**: стоящее тело остаётся grounded даже при нулевой
  пенетрации (Unity isGrounded parity, без ground-stick'а в game-code).
- **Floor snap** (`groundSnap > 0`, аналог Godot floor_snap_length): если
  после move тело не grounded и не движется вверх - телепорт вниз на
  groundSnap + Y-resolve; не нашли пол - позиция откатывается точно.
  Держит тело на поверхности при спуске со склонов/перегибов без отрыва.
  Caller включает только когда тело УЖЕ было grounded (см. KinematicBody2D).
- **maxFloorAngle** (последний параметр, радианы, default 45° - Godot
  floor_max_angle / Unity slopeLimit): максимальный угол поверхности,
  считающейся ПОЛОМ. Круче - no grounded, no вертикализация: тело
  естественно сползает.
- **Wedged support**: тело, зажатое в V-яме из too-steep поверхностей
  (спуск полностью заблокирован контактами), всё равно grounded
  (floorNormal = (0,1)) - яма escapable (прыжок работает), velocity
  game-кода не расходится.
- **floorNormal** в результате: настоящая нормаль опоры (склона/угла, ДО
  вертикализации), валидна при grounded - наклон спрайта, проекция
  velocity на пол. На SweepAABB-пути всегда (0,1).

### KinematicBody2D - game-driven body для player'а / NPC

Аналог Godot CharacterBody2D / Unity Rigidbody2D{Kinematic}. Тебя двигает
game-code (velocity), engine делает только collision-resolve.

**Единый collision-путь - PhysicsWorld.** Body не знает про Tilemap: тайлы
участвуют через `TilemapCollider` на Tilemap GameObject'е, polygon-террейн -
через PolygonCollider. Dispatch по типу sibling shape'а:
- `CapsuleCollider` / `CircleCollider` → `PhysicsWorld::SweepCapsule`
- `BoxCollider` / legacy `halfSize` → `PhysicsWorld::SweepAABB`

Sibling collider того же GameObject'а игнорируется (иначе body push'ался бы
от собственного hitbox'а). `Collider::offset` учитывается.

```cpp
// В сцене: map->AddComponent<TilemapCollider>();
auto* col  = AddComponent<CapsuleCollider>(0.3f, 0.5f);
auto* body = AddComponent<KinematicBody2D>();
// body->shape авто-detect'ится из sibling Collider'а на OnStart.

// В OnUpdate (game-code) - velocity:
body->velocity.x = Input::AxisX() * runSpeed;
if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;       // gravity by hand
if (body->IsOnFloor() && Input::IsKeyPressed(Key::Space)) {
    body->velocity.y = 10.0f;                                  // jump by hand
}
// Body сам делает MoveAndCollide(velocity*dt) в OnFixedUpdate.
// На столкновении X/Y velocity.X/Y зануляется.

// Query:
if (body->IsOnFloor())  { /* стою на чём-то */ }
if (body->IsOnWall())   { /* упёрся в стену */ }
if (body->IsOnCeiling()){ /* головой потолок */ }
auto& m = body->lastMove;  // полный MoveResult

// Пол под ногами (валидно при IsOnFloor):
Vec2  n     = body->GetFloorNormal();   // нормаль опоры (склон - настоящая)
float angle = body->GetFloorAngle();    // от горизонтали, рад (0.785 = 45°)
// Наклон спрайта по склону: sr->transform.SetRotation2D(-Mathf::Atan2(n.x, n.y));

// Лимит угла пола (Godot floor_max_angle / Unity slopeLimit):
body->maxFloorAngle = 30.0f * Deg2Rad;  // круче 30° - не пол, тело сползает
```

**Что body НЕ делает** (намеренно, это game logic):
- Не применяет gravity. Хочешь - пишешь `velocity.y -= g*dt;` в OnUpdate.
- Не делает Velocity Verlet. Default = простой Euler. Хочешь точный jump
  apex на любом FPS - `body->autoMove = false` и вызови `MoveAndCollide`
  с `delta.y = v.y*dt - 0.5*g*dt*dt` сам.
- Не делает jump-buffer / coyote / friction - всё это platformer-specific
  тюнинг, см. "Типичные ловушки". (Ground-stick для capsule-пути больше не
  нужен - ground probe в SweepCapsule держит grounded стабильно.)

**Что body делает:**
- Хранит velocity (Vec2).
- `MoveAndCollide(delta)` → `PhysicsWorld::SweepCapsule/SweepAABB` →
  resolve → пишет в transform.position. Возвращает `MoveResult` с
  hitX/Y/grounded/ceiling.
- `OnFixedUpdate` авто-вызывает `MoveAndCollide(velocity * dt)` если
  `autoMove = true` (default). На ударе обнуляет соответствующую
  компоненту velocity.
- **Floor snap**: поле `floorSnapLength` (default 0.4). Передаётся в
  SweepCapsule как groundSnap только когда `lastMove.grounded` - идущее
  по склонам тело не отрывается на перегибах (вершина склона, плато,
  смена угла), а прыжок и сход с обрыва snap НЕ ловит. 0 = выключить.
  Default 0.4 рассчитан на radius 0.3 + скорость ~7 на 60 FPS; крупнее
  или быстрее тело - увеличь.

Single-step API для нестандартных integration-схем:
```cpp
body->autoMove = false;   // отключить auto
// в OnUpdate (game-driven):
const Vec2 delta = { vx*dt, vy*dt - 0.5f*g*dt*dt };   // Velocity Verlet
auto r = body->MoveAndCollide(delta);
```

Прямые `Tilemap::MoveAABB` / `Tilemap::MoveCapsule` остаются как convenience
API (без PhysicsWorld, tile-grid only) - тот же resolve-код под капотом.

---

## AssetManager

Кэш ассетов с `weak_ptr` - автоматическая выгрузка когда никто не держит.

**Frame keep-alive (важно!)** - между двумя `LoadX` в одном кадре asset
гарантированно жив, даже если caller отбросил shared_ptr. Каждый
`Assets::LoadX` / `CacheX` кладёт strong-ref во внутренний список AssetManager'а;
`Application::Frame()` чистит его в начале каждого нового кадра. Защищает от
типичного бага: первый Load дропнут → weak_ptr expired → второй Load той же
URI делает re-load с **default options** (filter Linear, mip count, sRGB
flag сбрасываются - pixel-art становится blurry, и т.п.).

Для удержания дольше одного кадра - храни shared_ptr где-то постоянно
(component field, scene member, или через `PreloadManifest` который сам
держит strong-refs).

```cpp
// Через VFS-bundle (типично, shipping):
auto tex  = Assets::LoadTexture("fres://Sprites/player.png");
auto font = Assets::LoadFont   ("fres://SegoeUI");

// С диска (dev iteration без .fres, fallback):
auto tex = Assets::LoadTexture("assets/player.png");

// Процедурный (ключ задаёшь сам)
auto tex = Assets::GetOrCreateTexture("circle:255,230,51,255",
    []{ return MakeCircleTexture({1, 0.9f, 0.2f, 1}); });

// Управление
Assets::Current()->Unload("circle:255,230,51,255");   // удалить ключ из кэша
Assets::Current()->UnloadUnused();                    // очистить протухшие weak_ptr
Assets::Current()->Clear();                           // всё
```

`Application` владеет `AssetManager m_Assets`, регистрирует как `Assets::SetCurrent(&m_Assets)` автоматически.

Все `Load*` методы идут через `AssetManager::ReadAssetBytes(uri)` → сначала
VFS (mounted .fres), при промахе fallback на `std::ifstream(path)`. Это значит:

- если URI начинается с `fres://` - только VFS (нет disk-fallback)
- если URI без префикса - пробуется и VFS (как logical path), и disk

### Mount'ы: порядок, папка-overlay (`IO::DirMount`)

Mount'ы ищутся по порядку, первый найденный ключ побеждает. `MountFres` и
`Mount(m)` - в конец, `Mount(m, /*front*/ true)` - в начало (поверх паков).

```cpp
// Папка на диске поверх .fres (dev-overlay: свежий экспорт без пересборки пака).
IO::IMount* overlay = Assets::MountDirectory(tmpExportDir, /*front*/ true);
// ... fres://levels/a.bgl теперь читается из tmpExportDir/levels/a.bgl
Assets::Unmount(overlay);

// Свой backend: IO::FileSystem::Instance().Mount(std::make_unique<MyMount>(), front);
```

`DirMount`: `fres://<path>` → `<root>/<path>`. Ключи cooked-ассетов в .fres
БЕЗ расширения (STRIP_EXT pack'а), поэтому при промахе точного пути DirMount
дописывает расширения по порядку: `.fnt .ftex .fam .fsa .fgs .fspr .fsnd .fmesh .frt`,
потом `.png .jpg .jpeg .tga .bmp` - `fres://tiles_atlas` найдёт и
`tiles_atlas.ftex`, и сырой `tiles_atlas.png` (`IO::ReadTextureOrImage` читает
оба). `..` за root и абсолютные пути отвергаются; чтение с диска на каждый
запрос (без кэша файлов). Кэш AssetManager mount/unmount НЕ сбрасывает:
живые ассеты остаются прежними - для перезагрузки отпусти shared_ptr'ы (weak-кэш
протухнет). FileSystem потокобезопасна: чтение под shared-локом, Mount/Unmount -
под эксклюзивным (можно звать при живых worker'ах AsyncManifestLoader).

---

## ProjectSettings + пути ФС (Unity Application.*Path-аналог)

Куда игра пишет сейвы/настройки и где лежит exe - кросс-платформенно.

### Пути (`Fire2D::Platform::` + зеркала на Application)

```cpp
// Из любого места (free-функции), либо app.PersistentDataPath() и т.п.:
auto dir  = Fire2D::Platform::PersistentDataPath();   // сейвы/настройки, persists
auto exe  = Fire2D::Platform::DataPath();              // каталог exe (рядом ассеты)
auto tmp  = Fire2D::Platform::TemporaryCachePath();    // temp/cache

std::ofstream save(dir + "/save.dat");                 // dir уже создан
```

- `PersistentDataPath` = `<OS-appdata>/<company>/<product>` (Win: `%APPDATA%/…`;
  POSIX: `$XDG_DATA_HOME`|`~/.local/share`; Android: `internalDataPath` приложения;
  web: `/persistent` - нужен IDBFS для реального персиста). Создаётся при первом доступе.
- company/product берутся из **ProjectSettings** (см. ниже).

### Системный диалог выбора файла (`Platform/FileDialog.h`)

```cpp
Platform::OpenFileDialogDesc d;
d.title   = "Import a level";
d.filters = { { "Level", "*.json;*.lvl" } };       // пусто = все файлы
d.owner   = app.GetWindowGraphicsOutput();         // модально к окну игры
std::string path;
switch (Platform::OpenFileDialog(d, path)) {      // блокирует до закрытия, main-thread
    case Platform::FileDialogResult::Selected:    /* path - выбранный файл */ break;
    case Platform::FileDialogResult::Cancelled:   break;
    case Platform::FileDialogResult::Unsupported: /* свой fallback (путь из argv) */ break;
    case Platform::FileDialogResult::Failed:      break;   // детали в логе
}
```
- Строки UTF-8. Windows - Common Item Dialog (COM; поток в MTA -> диалог на
  временном STA-потоке без owner'а). Прочие платформы - `Unsupported`
  (`HasFileDialogs() == false`; web/Linux-портал - follow-up).
- Узкие file-API CRT (`fopen`/`ifstream`) читают UTF-8 путь только при UTF-8 code
  page процесса (manifest `<activeCodePage>UTF-8</activeCodePage>`, Win10 1903+);
  иначе путь вне ANSI code page перекодируй сам.

### Язык и тема ОС (`Platform/SystemPreferences.h`) + `Localization::Language`

```cpp
#include <Fire2D/Platform/SystemPreferences.h>
using Fire2D::Localization::Language;

switch (Platform::GetSystemLanguage()) {             // язык интерфейса ОС
    case Language::Russian:           LoadStrings("ru");      break;
    case Language::ChineseSimplified: LoadStrings("zh-Hans"); break;
    case Language::PortugueseBrazil:  LoadStrings("pt-BR");   break;
    default:                          LoadStrings("en");      // + Unknown / Unsupported
}
Localization::Locale loc = Platform::GetSystemLocale();  // language + tag "pt-BR" + languageCode + script + region
if (Platform::GetSystemTheme() == Platform::SystemTheme::Dark) UseDarkSkin();   // Unknown/Unsupported/Light/Dark

// Без ОС - для настроек игры и меню языков:
Localization::LanguageCode(Language::PortugueseBrazil);  // "pt-BR" - в файл настроек
Localization::LanguageFromCode("zh_TW.UTF-8");           // ChineseTraditional (регистр, '_', POSIX - не важны)
Localization::LanguageName(Language::Japanese);          // "Japanese"
Localization::LanguageNativeName(Language::Japanese);    // "日本語" - пункт меню (UTF-8, глифы в шрифте)
Localization::BaseLanguage(Language::PortugueseBrazil);  // Portuguese - запасной перевод
Localization::Locale::Parse("sr_RS@latin");              // Serbian, tag "sr-Latn-RS"
```
- **`Language`** (`Localization/Language.h`): `Unknown`, `Unsupported`, все 183 языка ISO 639-1
  (в порядке кодов), `Filipino` и варианты, на которые игры делят переводы (Steam / Unity):
  `ChineseSimplified` / `ChineseTraditional` (zh-Hans / zh-Hant; без письменности - по
  региону: TW/HK/MO - традиционный, CN/SG/MY - упрощённый), `PortugueseBrazil` (pt-BR),
  `SpanishLatinAmerica` (es-419 и страны региона, включая es-US). Голый `zh` - `Chinese`.
  Устаревшие коды ОС (`iw`, `in`, `ji`, `jw`, `mo`, `sh`) - к современным. В настройки
  пиши код (`LanguageCode`), не число. Имена и самоназвания - по CLDR.
- **`Locale::Parse`**: BCP 47 и POSIX (`ru_RU.UTF-8`, `@latin`/`@cyrillic`); нормализует
  регистр, отбрасывает расширения (`-u-`, `-x-`), extlang и варианты. Пусто / `C` /
  `POSIX` / мусор - `Unknown` с пустым `tag`; язык не из списка - `Unknown`, но
  `languageCode`/`tag` заполнены.
- **ОС** (читается при каждом вызове, без кэша - тему можно перечитывать на фокусе):

  | Платформа | Язык | Тема |
  |---|---|---|
  | Windows | язык отображения (`GetUserPreferredUILanguages`) | `AppsUseLightTheme`; нет значения (старые Windows) - Unsupported |
  | Linux | `LANGUAGE` / `LC_ALL` / `LC_MESSAGES` / `LANG` (порядок gettext) | Unsupported (xdg-portal - позже) |
  | Web, Android, macOS | Unsupported (пока не сделаны) | Unsupported |

  Язык - это язык интерфейса, а не региональный формат дат/чисел. Механизм per-OS -
  `SystemPreferences_Win32.cpp` / `_Generic.cpp` (выбор CMake'ом); новый порт (Android:
  `AConfiguration_getLanguage/getCountry` + `getUiModeNight`) - свой translation unit.
- Тесты: EngineTests `Localization` (таблица - каждый код читается обратно, разбор тегов,
  мусор, запрос к ОС на Windows).

### ProjectSettings - запечённый при сборке конфиг

Декларации `.projectsettings` пекутся `Fire2DSettingsc`'ом в бинарную структуру
(F2PS) и **embed'ятся в бинарь** (как `kShader_*`/`kIcon_Default`). Рантайм
читает запечённые поля - никакого файлового I/O. **Нет проектной декларации →
code-дефолты** (`company="DefaultCompany"`, `product="App"`, `version="0.1.0"`).

**Per-platform - отдельными файлами** (не блоками в одном). Папка проекта
содержит базовый `ProjectConfig` + опциональные `<Platform>PlatformConfig`
(`Windows`/`Web`/`Linux`); при сборке платформенный мёржится поверх базы.

```
project_settings/
    ProjectConfig.projectsettings        // база
    WindowsPlatformConfig.projectsettings // оверрайд + платформенные поля
    WebPlatformConfig.projectsettings
    AppIcon.png                          // иконка тоже тут (поле icon)
```
```
// ProjectConfig.projectsettings
projectsettings {
    company     "DefaultCompany"
    product     "ProjectName"
    version     "1.0.0"
    copyright   "(c) DefaultCompany"
    description "My game"
    icon        "AppIcon.png"              // лежит в самой project_settings/
}
// WebPlatformConfig.projectsettings - только отличия
projectsettings { product "ProjectName (Web)" }
```

**Единый хелпер `fire2d_add_project`** - вся идентичность проекта из конфига:
```cmake
# runtime-блоб + иконка (поле icon) + метаданные .exe (Windows VERSIONINFO).
fire2d_add_project(TARGET MyGame DIR project_settings)
```
Делает три вещи из конфига:
1. **Runtime** - `company/product/version` → persistentDataPath + `ProjectSettings::*`.
2. **Иконка** - поле `icon` → `Fire2DIconc` (window-иконка + Windows `.exe .ico`).
3. **Метаданные .exe (Windows)** - `company/product/version/copyright/description`
   → VERSIONINFO → Explorer → Свойства → Подробно.

Low-level: `fire2d_add_project_settings` (только runtime-блоб) и `fire2d_add_icon`
(только иконка) остаются для случаев без конфига / движкового дефолта.

```cpp
// Рантайм:
auto& co  = Fire2D::ProjectSettings::Company();   // "DefaultCompany"
auto& pr  = Fire2D::ProjectSettings::Product();
auto& ver = Fire2D::ProjectSettings::Version();
auto custom = Fire2D::ProjectSettings::Get("myKey", "fallback");  // расширяемо
```

Application на старте логирует identity + persistentDataPath. App-identity НЕ
живёт в `WindowDesc` (намеренно - это конфиг проекта, не параметр окна).
Пример: `demos/Sprites/project_settings/` (ProjectConfig + WebPlatformConfig).

---

## Сжатие - IO::Compression (свой LZ4)

LZ4 написан в движке (без сторонних библиотек), API - и для движка, и для игр:
сейвы, сетевые пакеты, кэши, свои паки и установщики. Форматы стандартные: блоки
читает любой LZ4-декодер, кадры `.lz4` открывает утилита `lz4`.

```cpp
#include <Fire2D/IO/Compression/Lz4.h>
namespace Lz4 = Fire2D::IO::Compression::Lz4;
using Fire2D::IO::Compression::CompressionLevel;

// Кадр (.lz4): самоописывающий - размер и xxHash32 содержимого внутри.
std::vector<uint8_t> packed = Lz4::Compress(bytes);                     // Fast по умолчанию
std::vector<uint8_t> restored;
std::string error;
if (!Lz4::Decompress(packed, restored, &error)) FIRE2D_WARN(error);    // обрезано / испорчено / не LZ4
if (Lz4::IsFrame(fileBytes)) { /* сжатый файл, а не сырой */ }

// Блок (сырой LZ4): размер распакованного хранит вызывающий (как .fpck).
std::vector<uint8_t> block(Lz4::CompressBound(raw.size()));
block.resize(Lz4::CompressBlock(raw.data(), raw.size(), block.data(), block.size(),
                                CompressionLevel::Max));               // 0 - не влезло
Lz4::DecompressBlock(block.data(), block.size(), out.data(), rawSize); // false - повреждён / не тот размер

uint32_t h = Fire2D::IO::XxHash32::Compute(data, size);                // + Crc32 рядом
```
- **Уровни** (`CompressionLevel`, на распаковку не влияют): `Fast` - жадный поиск,
  сотни МБ/с, ровня LZ4 default (в игре на лету); `High` - цепочки совпадений +
  ленивый выбор (~+2-3% к LZ4 HC12, ~90 МБ/с); `Max` - глубокие цепочки + lazy2
  (~+1.5% к HC12, ~15 МБ/с) - офлайн: Fire2DPackc, установщики.
- **Распаковка** ~3.7 ГБ/с (~70% эталонной библиотеки), строго в границах буферов:
  испорченный вход - `false`, не падение. Кадр ловит порчу суммами.
- **Кадр**: пишем независимые блоки по 4 МБ + размер + сумма содержимого (~23 байта
  накладных); читаем любые стандартные кадры (связанные блоки, суммы блоков, без
  размера, несколько кадров подряд, пропускаемые кадры), кроме кадров со словарём.
  Блок - до `kMaxBlockInput` (~2 ГБ).
- **CMake**: библиотека `Fire2DCompression` (статическая, заголовки без экспорта).
  Игре с движком ничего делать не надо (`Fire2D::Engine` линкует её PUBLIC);
  программе без движка (свой упаковщик, установщик) -
  `target_link_libraries(MyTool PRIVATE Fire2DCompression)`.
- **Совместимость** держат эталонные образцы (`tests/EngineTests/lz4`: блоки
  библиотеки LZ4 default/HC12, кадры python-lz4) + EngineTests Compression
  (правила формата нашего вывода, степень против HC12, порча, `.fpck`).
- **HARD BREAK (2026-11)**: вшитая библиотека lz4 и цель `Fire2DLz4` удалены. Было
  `LZ4_compress_HC(src, dst, n, cap, LZ4HC_CLEVEL_MAX)` → `Lz4::CompressBlock(src,
  n, dst, cap, CompressionLevel::Max)`; `LZ4_decompress_safe` → `Lz4::DecompressBlock`
  (возвращает bool, размер должен совпасть точно); `Fire2DLz4` → `Fire2DCompression`.

---

## Бинарная сериализация - IO::Serialization::Iris

Независимый бинарный формат для внутренних данных. Библиотека `Fire2DIris` (alias
`Fire2D::Iris`) не зависит от `Fire2DEngine`, JSON, `Scene` и игровых типов; ядро её
не линкует. Подключение без движка: `target_link_libraries(MyTool PRIVATE Fire2D::Iris)`.

```cpp
#include <Fire2D/IO/Serialization/Iris.h>
namespace Iris = Fire2D::IO::Serialization::Iris;

Iris::Writer w;
w.BeginObject();
w.Write(Iris::FieldIdOf("speed"), 5.0f);
w.EndObject();
auto bytes = w.TakeData();                       // пусто, если документ не завершён/ошибка

Iris::Reader r(bytes);
r.BeginObject();
float speed = 1.0f;
auto status = r.Read(Iris::FieldIdOf("speed"), speed);
r.EndObject();
r.Finish();                                     // false на повреждении/лишних байтах
```

- Заголовок `IRIS`, версия 1, little-endian. Поле: `FieldId u64 + WireType u8 +
  size u32 + payload`; массив дополнительно хранит `count u32`. Явные размеры позволяют
  пропускать неизвестные поля и проверять границы без промежуточного DOM.
- `ReadStatus::{Ok, Missing, Error}`: отсутствующее поле оставляет C++-дефолт и не
  считается ошибкой. `FieldIdOf`/`TypeIdOf` - стабильный FNV-1a 64, не `std::hash`.
- Примитивы, enum, строки, bytes, вложенные объекты/массивы, `ObjectRef` и `AssetRef`.
  Указатели и runtime-объекты движка формат не знает.
- Тесты: отдельный headless `IrisTests` (332 checks, включая рефлексию), линкуется
  только с `Fire2DIris` и её SerializationCore-зависимостью.

### Форматно-независимая рефлексия - IO::Serialization

`Fire2DSerializationCore` (alias `Fire2D::SerializationCore`) содержит абстрактные
`Reader`/`Writer`, `TypeRegistry` и макросы. Он не включает IRIS и не знает о `Scene` или
`Component`; `Iris::Reader`/`Writer` реализуют эти интерфейсы. Регистрация находится в
самом классе, центрального списка типов нет:

```cpp
class Player {
    FIRE2D_SERIALIZABLE(Player, "game.player")
public:
    float speed = 5.0f;
    FIRE2D_SERIALIZE_FIELD(speed)
private:
    int maxHp = 100;
    FIRE2D_SERIALIZE_FIELD(maxHp)              // приватные поля поддерживаются
};
// Наследник: FIRE2D_SERIALIZABLE_BASE(Player, Entity, "game.player")
// Явный ID:  FIRE2D_SERIALIZE_FIELD_ID(maxHp, 17)
```

`TypeRegistry::Write/Read` работают с `Serialization::Writer/Reader`, поддерживают
наследование (включая корректный base-cast), enum, строки, bytes, `std::vector` и
вложенные `FIRE2D_SERIALIZABLE`-объекты.
Поля имеют стабильные ID, пишутся детерминированно; отсутствующие при чтении поля
оставляют C++-дефолты. Коллизии типов/полей отклоняются при регистрации.

### Сцены - Fire2D::SceneSerialization

Отдельная библиотека `Fire2DSceneSerialization` линкует `Fire2D::Engine` и
`SerializationCore`, но не IRIS. `SceneSerializer::Write/Read` принимает абстрактные
`Writer`/`Reader`; байтовый backend выбирает приложение. `Fire2DEngine` этот слой не
линкует и по-прежнему не знает ни о сериализации, ни о её формате.

```cpp
class PlayerController : public Behaviour {
    FIRE2D_COMPONENT(PlayerController, Behaviour, "game.player_controller")
public:
    float speed = 5.0f;
    FIRE2D_SERIALIZE_FIELD(speed)
};
// Наследник GameObject: FIRE2D_GAME_OBJECT(Enemy, GameObject, "game.enemy")
```

`SceneTypeRegistry` хранит deferred-фабрики Component/GameObject отдельно от полей.
`InstantiateDeferred` / `AddComponentDeferred` не зовут `OnInit`/`OnAttach`;
`Behaviour::SetEnabledDeferred` применяет enabled без callback'ов. Загрузчик сначала
читает поля, проверяет ID/родительские циклы и завершает документ, затем строит
иерархию без уведомлений и только потом зовёт `OnInit`/`OnAttach`. Неизвестные типы -
ошибка, а не молчаливая потеря данных.

`WeakRef<T>` и существующие указатели на Component/GameObject пишутся как ObjectRef.
Writer получает карту указатель→ID через UserData, ID назначаются всем объектам до
записи полей, поэтому ссылки вперёд/назад и циклы работают. При чтении ссылки
откладываются до создания всех объектов и разрешаются до lifecycle; отсутствующая
цель или неверный тип - ошибка. Адрес нормализуется к Component/GameObject для
множественного наследования.

Зарегистрированы `GameObject`, `UI::Selectable`, `Button`, `Toggle`, `Image`, `Text`,
`SpriteRenderer`, `TextRenderer`, их базы `Graphic`/`Renderer` и `Navigation`.
Сохраняются поля, цвета, UV, layout-текста, render-sort и ссылки. `IEnabled::SetEnabledDeferred`
даёт единый deferred-enabled для Behaviour/Renderer/Light/Volume.

`AssetRef<T>` хранит стабильный URI и пишется как AssetRef. Для существующих
`shared_ptr<Texture/Font/...>` `AssetManager::FindAssetKey` делает обратный lookup
указатель→ключ кэша; чтение идёт через `LoadTexture`/`LoadFont`/другой LoadX. Null =
пустая ссылка. Ресурс без ключа, отсутствующий AssetManager или неудачная загрузка -
ошибка, а не молчаливая потеря. Custom Material без ассет-ключа также отклоняется.
Остальные встроенные типы не выдаются за сериализованные: пока они не зарегистрированы,
сохранение явно возвращает ошибку. Тесты: `SceneSerializationTests` (142 checks).

---

## Сериализация - IO::Serialization::Json

Свой JSON (без сторонних библиотек) для конфигов, сейвов, уровней, ответов сервера:
дерево документа, строгий разбор (RFC 8259) и JSONC, запись с отступами, структуры
<-> JSON одним макросом, файлы (атомарно, опционально LZ4), JSON-ассеты. Ничего не
бросает: ошибки - значениями, с позицией или путём в документе.

```cpp
#include <Fire2D/IO/Serialization/Json.h>
namespace Json = Fire2D::IO::Serialization::Json;

// Разбор
Json::ParseResult r = Json::Parse(text);                     // строго (RFC 8259)
if (!r) FIRE2D_WARN(r.error.ToString());                     // "line 3, column 8: expected ',' or '}'"
auto cfg = Json::Parse(text, Json::ParseOptions::Jsonc());   // + комментарии и висячие запятые

// Чтение: не бросает и не создаёт - нет ключа / не тот тип -> Null, у As* - дефолт
const Json::Value& doc = r.value;
int64_t id   = doc["data"]["items"][0]["id"].AsInt();        // чего-то нет - 0
float   hp   = doc["hp"].AsFloat(100.0f);
auto    name = doc.Get("player", std::string("anon"));       // любой тип с FromJson
const Json::Value& v = doc.At("/data/items/0/id");           // JSON Pointer (RFC 6901)
for (auto& [key, value] : doc["stats"].Items()) {}           // объект, порядок ключей - как в файле
for (auto& e : doc["items"].Elements()) {}                   // массив

// Сборка
Json::Value req = Json::Object{ { "version", 3 }, { "pos", Math::Vec2{ 1, 2 } } };
req["meta"]["build"] = "1.4.2";                              // неконстантный [] создаёт путь
req["tags"].Push("beta");
std::string body   = req.Dump();                             // компактно
std::string pretty = req.Dump({ .indent = 2, .sortKeys = true });
Json::Value settings = defaults;
settings.Merge(userOverrides);                               // Merge Patch (RFC 7386): null удаляет ключ
```

### Структуры: FIRE2D_JSON

```cpp
enum class Weapon { Sword, Bow, Staff };
FIRE2D_JSON_ENUM(Weapon, Sword, Bow, Staff)        // в файле "Bow" (число тоже читается)

struct Item { std::string id; int count = 1; };
FIRE2D_JSON(Item, id, count)                       // ключи = имена полей

struct SaveData {
    std::string                name;
    int                        level  = 1;
    Weapon                     weapon = Weapon::Sword;
    std::vector<Item>          items;
    std::optional<std::string> guild;              // пусто - ключа нет в файле
    Math::Vec2                 pos;
    Color                      tint = Color::White();
};
FIRE2D_JSON(SaveData, name, level, weapon, items, guild, pos, tint)
FIRE2D_JSON_NAMED(Player, (name, "player_name"), (hp, "HP"))   // свои ключи

std::string text = Json::Serialize(save, { .write = { .indent = 2 } });
if (auto err = Json::Deserialize(text, save))
    FIRE2D_WARN(err->ToString());                  // "items[3].count: expected integer, got string"
Json::Value tree = Json::ToValue(save);            // дерево: дописать поля, отправить
Json::FromValue(resp["player"], player);           // часть документа
auto items = doc["items"].As<std::vector<Item>>(); // или TryAs<T>() -> std::optional
```
- Макросы - **после** типа, в **том же** пространстве имён (функции находит ADL).
- Типы полей: `bool`, целые (диапазон проверяется: 300 в `uint8_t` - ошибка, `2.5` в
  `int` - ошибка, `2.0` - можно), `float`/`double`, `std::string`, `Json::Value` (как
  есть), enum (без макроса - числом), `std::vector`/`std::array<T, N>` (размер
  проверяется)/`std::optional`/`std::map`/`std::unordered_map` (ключ - строка или целое),
  вложенные структуры, `Vec2/3/4`, `Quat` (`[x, y, z, w]`), `Rect` (`[x, y, w, h]`),
  `Color` (`[r, g, b, a]`, читается и `"#RRGGBB"` / `"#RRGGBBAA"`).
- Нет поля в JSON - остаётся значение по умолчанию. Пустой `optional` не пишется
  (`SerializeOptions::writeNulls` - пишется `null`).
- `DeserializeOptions`: `requireAll` (нет не-optional поля - ошибка "missing field 'x'"),
  `rejectUnknown` (лишний ключ - ошибка), `naming`, `parse` (опции разбора).
- **Политика имён** `Naming::AsIs | SnakeCase | CamelCase | PascalCase` (в Serialize- и
  Deserialize-опциях): C++ `maxHP` / `playerName` <-> JSON `"max_hp"` / `"player_name"`
  (сервер со snake_case без переименования полей). Ключи `_NAMED` не переводятся.
  `Json::ApplyNaming(name, naming)` - сама функция.
- Ошибка - первая, с путём (`items[3].count`, `stats["a b"]`); поля, прочитанные до неё,
  уже записаны.
- **Свой тип** - две функции в его пространстве имён:
```cpp
void ToJson(Json::Value& out, const Money& m, const Json::SerializeOptions&) { out = m.cents; }
bool FromJson(const Json::Value& in, Money& m, Json::ReadContext& ctx) {
    if (!in.IsInteger()) return ctx.TypeMismatch("integer", in);   // путь добавится сам
    m.cents = in.AsInt();
    return true;                                                   // ctx.Fail("...") - своя ошибка
}
```

### Файлы и ассеты

```cpp
Json::SaveFile(Platform::PersistentDataPath() + "/save.json", Json::ToValue(save));
std::string error;
if (!Json::SaveFile(path, tree, { .write = { .indent = 2 }, .compress = true }, &error)) ...
Json::ParseResult r = Json::LoadFile(path);            // сжатый распаковывается сам; error.source = путь

auto balance = Assets::LoadJson("fres://Config/balance.json");   // shared_ptr<const Json::Value>
int hp = (*balance)["enemyHp"].AsInt();
```
- `SaveFile` атомарный (дефолт): пишет `<path>.tmp` и заменяет файл - выключенная
  посреди записи игра не оставит битый сейв. `compress` - кадр LZ4 (`IO::Compression`).
- `Assets::LoadJson` - через VFS (`fres://` и диск), разбор JSONC, weak-кэш (один
  документ на всех); битый / нет файла - `nullptr` + warning с позицией. `.json`
  пакуется как есть (с расширением в пути).

### Детали

- **Числа**: целые - точно (`int64`, больше `INT64_MAX` - `uint64`: 64-битные id сервера
  не теряются), дробные - `double`, запись кратчайшая точная (`0.1` -> `0.1`), у целого
  `double` остаётся `.0`; NaN/Inf пишутся `null`. `AsInt()` у `2.5` - дефолт, у `1.0` - 1.
  За пределами double: больше - ошибка "number is out of range", меньше - ±0
  (направление - по порядку числа: `0.4e99999` - ошибка, `123e-999` - 0).
- **Объект** хранит ключи в порядке добавления (чистые диффы сейвов и уровней); с 16
  ключей - хеш-индекс. Повтор ключа при разборе: последний побеждает
  (`DuplicateKeys::Error` - ошибка). `==` сравнивает числа по значению, объекты - без
  учёта порядка.
- **Разбор**: без рекурсии (вражеское `[[[[...` - ошибка, не переполнение стека),
  `maxDepth` 256, проверка UTF-8, суррогатные пары `\u`, BOM пропускается, позиция
  ошибки - строка и столбец в символах.
- **Запись** (`WriteOptions`): `indent` (-1 - компактно), `sortKeys`, `escapeUnicode`
  (только ASCII на выходе), `inlineScalarArrays` (`[1, 2, 3]` одной строкой при отступах);
  битый UTF-8 в строке пишется как U+FFFD.
- **Скорость** (файл 29 МБ): разбор ~65 МБ/с, запись ~140 МБ/с (Python json: 76 / 93).
- **CMake**: библиотека `Fire2DSerialization` (статическая, зависит только от
  `Fire2DCompression`). Игре ничего делать не надо (`Fire2D::Engine` линкует её PUBLIC);
  программе без движка - `target_link_libraries(MyTool PRIVATE Fire2DSerialization)`.
- HTTP-клиента в движке нет: тело запроса - `Dump()`, ответ - `Parse()`; транспорт - на
  стороне проекта.
- Тесты: EngineTests `Json/Parse`, `Json/Value`, `Json/Mapping`, `Json/File`. Сверено с
  JSONTestSuite (nst, в репо не входит): y_ 95/95 принято, n_ 188/188 отклонено, всё
  принятое переживает `Dump` -> `Parse`. Из i_ (на усмотрение) отклоняются: одиночные
  суррогаты `\uD800` и битый UTF-8 (строгость), UTF-16-вход, вложенность > `maxDepth`.

---

## Asset bundles - .fres / .fpck + Fire2DPackc

Игровые ассеты упаковываются offline в **`.fres`** (Fire2D Resource - точка
входа) + один или несколько **`.fpck`** (Fire2D Package - bundle с контентом).
`.fpck` может лежать inline внутри `.fres` (default) или external отдельным
файлом (для DLC/patches).

### Pipeline

```
demos/<MyDemo>/assets/                  ← source (PNG, OGG, .font, ...)
                ↓ fire2d_add_font / fire2d_add_textures / ...
build/.../library/                      ← intermediate (.fnt, .ftex)
                ↓ fire2d_add_pack → Fire2DPackc.exe
bin/<MyDemo>.fres                       ← shipped bundle
```

### CMake helper

Два paradigm'а:
- **Umbrella `fire2d_add_assets`** (recommended) — сканит SOURCE_DIR, dispatch'ит
  cooker'ы автоматом по расширению, читает `.meta` siblings для per-file overrides.
  Минимум boilerplate в CMakeLists.
- **Low-level explicit `fire2d_add_<font/shader/textures/...>`** — для тонкого
  контроля (cooker args, custom OUTPUT_DIR, embedded vs external mode, asset вне
  стандартного assets/ layout'а).

Все cooked-helpers по умолчанию пишут в per-target `${CMAKE_CURRENT_BINARY_DIR}/
library/` и регистрируют output через `FIRE2D_PACK_DEPS`, поэтому
`fire2d_add_pack` без аргументов автоматом подбирает их (плюс корректный build-
order).

#### Pattern A: `fire2d_add_assets` (umbrella)

```cmake
add_executable(DemoMyDemo src/Main.cpp)
target_link_libraries(DemoMyDemo PRIVATE Fire2D::Engine)

# Один scan-call закрывает все стандартные cookers (.shader, .font, .manifest,
# .spriteatlas, .sprite, .png/.jpg/.tga/.bmp, .wav/.ogg/.flac/.mp3 → .fsnd,
# .gltf/.glb/.fbx/.obj → .fmesh).
# Unknown extensions (.sf2/.mid/.json/etc) — auto-raw copy в library/.
# Per-file overrides через `<file>.meta` (см. ниже).
# Ключ в .fres - путь от SOURCE_DIR без расширения у ВСЕХ видов, включая
# .shader/.raytrace: assets/Shaders/Toon.shader -> fres://Shaders/Toon
# (HARD BREAK 2026-11: раньше шейдеры ложились в корень - fres://Toon).
fire2d_add_assets(TARGET     DemoMyDemo
                  SOURCE_DIR assets
                  [EXCLUDE   <regex>])   # relative-path regex skip

fire2d_add_pack(TARGET DemoMyDemo)        # default SOURCES = library/
```

**`.meta` файлы (sibling per-asset):**
```
// assets/Sprites/Player.png.meta — per-file image options
mipmaps     true
srgb        true
compression auto     // auto | none | bc7 | bc6h (+ compression.<платформа>) - см. "Сжатие текстур"

// assets/Raw/Config.shader.meta — keep shader source as-is in bundle
pack     raw       // cook (default) | raw (copy as-is) | skip (don't pack)

// assets/Music/Stage1.ogg.meta — звук (полный список ключей - секция .fsnd)
load       stream
loop_start 12.48

// assets/Models/Ship.fbx.meta — 3D-модель (секция "3D-модели и освещение")
scale          0.01
embed_textures true
```

Файлы с `pack skip` полностью игнорируются. С `pack raw` копируются в `library/`
как есть (entry в bundle с original name). `pack cook` (default) — dispatch к
cooker'у по расширению.

Когда `fire2d_add_assets` вызван, на target ставится свойство
`FIRE2D_ASSETS_HANDLED=ON`, и `fire2d_add_pack` skip'ает default safety-net
`EXCLUDE_EXT` (assets уже отфильтровал всё лишнее).

#### Pattern B: low-level explicit

```cmake
add_executable(DemoMyDemo src/Main.cpp)
target_link_libraries(DemoMyDemo PRIVATE Fire2D::Engine)

# .font → library/<name>.fnt
fire2d_add_font(TARGET DemoMyDemo ASSET assets/SegoeUI.font)

# Bulk PNG/JPG/TGA → library/<...>/<name>.ftex (опционально mipchain)
fire2d_add_textures(TARGET     DemoMyDemo
                    SOURCE_DIR assets
                    MIPMAPS)

# Default SOURCES = library/. Для не-cooked файлов (audio и т.п.) — добавь
# assets/ и отсеки source-форматы которые уже cooked'ом заменены. (Default
# EXCLUDE_EXT в fire2d_add_pack уже включает все Fire2D source-форматы как
# safety net — этот ручной EXCLUDE_EXT тут для совместимости и наглядности.)
fire2d_add_pack(TARGET      DemoMyDemo
                SOURCES     "${CMAKE_CURRENT_BINARY_DIR}/library" assets
                EXCLUDE_EXT .png .jpg .jpeg .tga .bmp)
# Опции: [OUTPUT path] [NAME logical] [EXTERNAL] [STRIP_EXT ...]
```

Mix-style **тоже OK** — можно вызвать explicit `fire2d_add_shader(MODE EMBED)`
для одного шейдера, потом `fire2d_add_assets(SOURCE_DIR assets)` для остального.
Explicit регистрирует свой input в `FIRE2D_REGISTERED_ASSETS`, assets его skip'ает
(no double-cook). Live примеры: `demos/UiDemo` (umbrella) vs `demos/SpriteMaterialDemo`
(low-level explicit) — оба собирают идентичный .fres.

`SOURCES` принимает несколько папок - мерж по relative path. Дубликаты
overlay'ятся (последний выигрывает) - позволяет cooked'у перекрывать source.

**Удалённый ассет уходит из `.fres`** (после reconfigure - как и новый): выход,
который прошлая конфигурация регистрировала в `FIRE2D_PACK_DEPS`, а эта нет,
стирается из `library/` (папка пакуется сканированием); список входов пака
пишется в `CMakeFiles/fire2d_pack_<target>/inputs.txt` (только при изменении) и
входит в DEPENDS - пропавший вход ninja сам пересборкой не считает. Раньше
удалённый ассет оставался в `.fres` до чистой сборки.

**STRIP_EXT** в `fire2d_add_pack` по умолчанию = `.fnt .ftex .fam .fsa .fgs
.fspr .fsnd .fmesh .frt` - cooked
artefacts хранятся в `.fres` БЕЗ расширения (Unity-style). Это значит:
`assets/Sprites/Player.png` → `cooked/Sprites/Player.ftex` → entry в
`.fres` = `Sprites/Player`, runtime пишет `Assets::LoadTexture("fres://Sprites/Player")`.
Два ассета с одним stem'ом в одной папке (`Ship.fbx` + `Ship.png` -> `Ship.fmesh` +
`Ship.ftex` -> оба `Models/Ship`) - **ошибка сборки** Fire2DPackc (раньше один молча
затирал другой): переименуй исходник (`Ship_albedo.png`).

### Runtime

```cpp
class Game : public Application {
public:
    void OnInit() override {
        // Bundle грузится сразу - header + global asset index
        // (sub-ms). .fpck blob'ы открываются лениво при первом запросе.
        Assets::MountFres("MyDemo.fres");
        LoadScene(std::make_unique<MyScene>());
    }
};

// Внутри сцены - URI без расширений (cooked stripped):
auto tex  = Assets::LoadTexture("fres://Sprites/Player");   // .ftex
auto font = Assets::LoadFont   ("fres://SegoeUI");          // .fnt
auto clip = Assets::LoadAudioClip("fres://Audio/Laser");     // .fsnd
```

### Формат

`.fpck` - `Fire2D/IO/Fpck/`:
- `FpckHeader` (32 B) + `FpckEntry[N]` (32 B каждая) + StringPool + DataBlob
- Per-entry: `nameOffset/nameLen`, `codec` (Raw | Lz4), `crc32` (RAW data),
  `rawSize`, `compressedSize`, `dataOffset`
- LZ4 - стандартный блок, свой код (`IO::Compression::Lz4`, уровень `Max`) с
  auto-fallback на Raw если выигрыш < 5%

`.fres` - `Fire2D/IO/Fres/`:
- `FresHeader` (32 B) + `FresFpckEntry[F]` (40 B) + `FresAssetEntry[N]` (16 B)
  + StringPool [+ inline FPCK blobs]
- `FresFpckEntry`: flags Inline/External, `crc32` всего .fpck, `fileOffset/Size`
- `FresAssetEntry`: глобальный path → (fpckIndex, entryIndex)
- Mount парсит header+tables → `unordered_map<path, (fpck, entry)>`

CRC32 (IEEE 802.3) проверяется на двух уровнях: per-entry RAW data + всего
`.fpck` blob'а при первом открытии.

### Кодек

LZ4 - собственный код движка (`IO::Compression`, см. секцию "Сжатие"), сторонней
библиотеки нет. Формат блоков стандартный: старые `.fres`, упакованные раньше
библиотекой LZ4, читаются как есть. Другой кодек (zstd и т.п.) добавится новым
значением FpckCodec - старые `.fres` продолжат читаться.

### Текстура: данные ассета (`IO::TextureData`) и запечённый `.ftex`

Как в Unity: рантайм-объект (`Graphics::Texture`, Unity Texture2D) о файлах не знает -
создаётся из **данных** (`IO::TextureData`); формат файла знает только сериализация.
Импортёр (`Fire2DTexc`, а также Atlasc / Spritec) один раз декодирует PNG/JPG/TGA/HDR и
пишет запечённый ассет; рантайм берёт уровни как есть (memcpy в RHI).

```cpp
// Данные на CPU (любой поток): размер, формат, sRGB, premultiplied, порядок строк блоков,
// запечённый фильтр, уровни подряд (Unity GetPixelData / Mesh.MeshData).
IO::TextureData data;
IO::ReadTextureData(std::move(fileBytes), data, &error);      // запечённый: уровни без копии
IO::DecodeImage(pngBytes, size, data, &error);                // картинка (Unity ImageConversion.LoadImage)
IO::ReadTextureOrImage(std::move(bytes), data, &error);       // любое из двух - по магии
auto file = IO::WriteTextureData(data);                       // запись (тулы-импортёры)

// Процедурно: тот же путь.
data = {}; data.width = 256; data.height = 256; data.format = IO::TextureFormat::RGBA8;
data.AddLevel(pixels);                                        // mip 0 (+ следующие уровни)

auto tex = Graphics::Texture::Create(data, opts);             // главный поток
Graphics::Texture::PrepareData(data);                         // заранее, на любом потоке
auto t2  = Graphics::Texture::FromPixels(px, w, h, RHI::PixelFormat::RGBA16F, opts);   // формат устройства
auto t3  = Assets::LoadTexture("fres://Sprites/Player");      // по пути - через кэш
```
- **`IO::TextureFormat`** - формат данных (Unity TextureFormat): `RGBA8`, `R8`, `BC7`, `BC6H`,
  `RGBA16F`; `RHI::PixelFormat` - формат устройства (Unity GraphicsFormat), сопоставление -
  в `Texture::Create` (sRGB - только при linear-пайплайне). `TextureLevelBytes`,
  `TextureBytesPerPixel`, `TextureFormatName`.
- **`Texture::Create`**: формат, который устройство не читает (блоки без поддержки, блоки под
  другой порядок строк), распаковывается на CPU (как Unity); запечённый `filter` сильнее
  `opts`; один уровень + `opts.mipmaps` - мипы строит устройство (не у блоков).
  `PrepareData` делает распаковку заранее (фоновая загрузка): дальше `Create` заливает как есть.
- **Файлы** (`IO/Texture/`): `TextureData.h`, `TextureFormat.h`, `TextureFilterChoice.h`,
  `TextureSerialization.h` (чтение/запись - единственное место, знающее раскладку; только
  заголовки - тулы без движка), `ImageConversion.h` (картинки через stb_image),
  `Layout/` (`TextureHeader`, `TextureFlags` - байты файла), `Codec/` (BC7 / BC6H).
  В Graphics: `Texture.cpp` (создание), `TextureDecode.cpp` (распаковка под устройство).

Раскладка `.ftex` (версия 2; версия 1 читается):
```
TextureHeader (28 B): magic 'F2DT', version, flags (SRgb | PremulAlpha | RowsBottomUp |
                      фильтр в битах 3-4), width, height, format, mipCount, dataSize
уровни подряд: mip0, mip1, ... - TextureLevelBytes(format, w, h) каждый
```
Чтение проверяет магию, версию (новее движка - ошибка "re-cook"), формат, цепочку
уровней и dataSize.

**Y-orientation invariant**: pixel data во ВСЁМ engine space - **top-down**
(row 0 = top of image, PNG-natural): картинки, уровни `.ftex`, атласы глифов,
процедурные пиксели (`Texture::Create` / `FromPixels`). RHI слой (`GLES3Device::CreateTexture`
для OpenGL/GLES) переворачивает строки на заливке (GL native UV = bottom-up); D3D12 -
как есть. Буфер снизу вверх (glReadPixels) - `IO::FlipPixelsY` заранее.
Единственное исключение - блочно-сжатые уровни под бэкенд с началом снизу:
`TextureData::rowsBottomUp` (флаг `RowsBottomUp`), их нельзя перевернуть на заливке (см. ниже).

**HARD BREAK (2026-11)**: `Texture::FromFile` / `FromMemory` / `FromTextureBlob` /
`DecodeFromMemory` / `CreateFromDecoded` / `DecodedTexture` удалены. Было -> стало:
`Texture::FromFile(path)` -> `Assets::LoadTexture(path)` (диск тоже); `FromMemory(bytes)` ->
`IO::ReadTextureOrImage(bytes, data)` + `Texture::Create(data)`; `DecodeFromMemory` +
`CreateFromDecoded` -> `ReadTextureOrImage` + `PrepareData` (worker) и `Create` (main).
Заголовки: `IO/Texture/Ftex/*` -> `IO/Texture/` (`TextureSerialization.h` вместо `Ftex.h`,
раскладка - `Layout/`); флаг `FlipYBaked` -> `RowsBottomUp`. Ассеты не перекукиваются
(байт в байт прежние).

### Сжатие текстур - BC7 / BC6H (свои кодировщики, per-platform)

Текстуры пекутся блоками GPU: в видеопамяти и в архиве в разы меньше, загрузка -
memcpy блоков. Кодировщики и распаковщики - свои (`Fire2DTextureCodec`, без
сторонних библиотек); выбор - в `.meta` по целевой платформе.

| Формат | Что | Бит/пиксель | Для чего |
|---|---|---|---|
| `BC7` (+ `_SRGB`) | RGBA, 8 режимов, разбиения | 8 (RGBA8 - 32) | цвет, альфа, карты нормалей |
| `BC6H` | HDR RGB (half, без знака) | 8 (RGBA16F - 64) | `.hdr` небо, световые карты |

```
// assets/Textures/Hull.png.meta
compression         auto      // auto (дефолт) | none | bc7 | bc6h
compression.android none      // ключ платформы перекрывает: windows | linux | web | android
quality             normal    // fast | normal | slow - перебор кодировщика BC7
```
- **auto** (политика в Fire2DTexc - он знает размер и вид картинки): windows / linux -
  **BC7**, исходник `.hdr` - **BC6H**; web и android - без сжатия (ASTC / ETC2 - следующий
  шаг). Без сжатия всегда: `filter nearest` (пиксель-арт - точные пиксели), R8
  (`--single-channel`), стороны не кратны 4 (молча; явный `bc7` на такой картинке -
  ошибка сборки: верхний уровень BC в D3D12 кратен 4).
- **Целевая платформа** - `fire2d_target_platform()` (`cmake/Fire2DPlatform.cmake`): по
  тулчейну, `-DFIRE2D_TARGET_PLATFORM=web` - собрать пак под другую. Та же функция
  выбирает `<Platform>PlatformConfig` у ProjectSettings.
- **Порядок строк блоков** - под основной бэкенд (`fire2d_target_rows_bottom_up()`):
  Windows с `d3d12` первым в `FIRE2D_RHI_BACKENDS` - сверху вниз, иначе снизу вверх
  (`--flip-y` + `rowsBottomUp`).
- **Загрузка** (`Texture::Create` / async preload): блоки идут на GPU как есть, если
  устройство формат поддерживает (`SupportsTextureFormat`: D3D12 - всегда, GL - расширение
  `GL_EXT/ARB_texture_compression_bptc`, лог `bptc=yes`) и порядок строк совпадает; иначе
  распаковка на CPU (BC7 -> RGBA8, BC6H -> RGBA16F) с warn-once (с причиной) - GL-откат на
  Windows-паке работает, просто дольше грузится. sRGB-флаг -> `BC7_SRGB` (при linear-пайплайне).
  Мипы сжатой текстуры - только запечённые (рантайм их не строит). Лог при старте:
  `Compressed textures: BC7, BC6H` (или `none (decoded on the CPU)`).
- **Запрос из игры** (Unity `SystemInfo.SupportsTextureFormat`, `Graphics/TextureFormatSupport.h`):
  ```cpp
  switch (Graphics::GetTextureFormatSupport(IO::TextureFormat::BC7)) {   // + srgb вторым
      case Graphics::TextureFormatSupport::Native:      break;   // GPU читает как есть
      case Graphics::TextureFormatSupport::Decoded:     break;   // CPU-распаковка: дольше, VRAM x4
      case Graphics::TextureFormatSupport::Unsupported: break;   // неизвестный формат / нет устройства
  }
  Graphics::GetTextureFormatSupport(data);              // конкретные данные: + sRGB и порядок строк
  Graphics::SupportsTextureFormat(IO::TextureFormat::BC6H);   // == Native
  Graphics::SupportsTextureFormat(RHI::PixelFormat::RGBA16F); // формат устройства
  ```
  По живому устройству (D3D12, GL-драйвер, браузер); до `OnInit` и без устройства -
  `Unsupported`. Перегрузка по `TextureData` - ровно решение `Texture::Create` (он зовёт её же):
  блоки под чужой порядок строк - `Decoded`. `IO::TextureFormatName(fmt)`,
  `TextureFormatSupportName(s)` - для логов.
- **RHI**: `PixelFormat::BC7 / BC7_SRGB / BC6H`, `RHI::IsBlockCompressed(fmt)`,
  `RHI::BlockCompressedBytes(w, h)`; D3D12 - DXGI BC7/BC6H_UF16 (заливка через
  `GetCopyableFootprints`), GL - `glCompressedTexImage2D`.
- **Кодировщик BC7** (`IO::Bc7::EncodeBlock(pixels, block, { quality, alphaWeight })`):
  главная ось (PCA) -> концы -> квантование с p-битами -> индексы -> уточнение наименьшими
  квадратами; разбиения на 2/3 области ранжируются по остатку вне главной оси; режимы по
  качеству: `Fast` - 6 + 1 (+ 5 для альфы), `Normal` - + 0/2/3/4/7, 6 и 3 лучших разбиения,
  `Slow` - 16 и 8. Непрозрачный блок даёт альфу ровно 255. BC6H (`IO::Bc6h`) - пока только
  режим 11 (одна область, концы 10 бит, подбор в шкале битов half): плавный HDR (небо,
  световые карты, эмиссия) - точно, блок с двумя независимыми градиентами (тёмный канал
  меняется по Y, яркий по X) - заметная ошибка; распаковщик - тот же режим 11. Картинка целиком -
  `IO::BlockCompression::CompressBc7 / CompressBc6h` (все ядра), `Decompress*`.
- **Файлы**: кодеки - `IO/Texture/Codec/` (`BlockCompression.h`, `Bc7.h`, `Bc6h.h`), их код -
  `src/IO/Texture/Codec/{Bptc,Bc7,Bc6h}/` (общие таблицы BPTC, кодировщик/распаковщик
  каждого формата); данные и сериализация - см. "Текстура: данные ассета".
- **Цифры** (аватар шоукейса, 6 текстур 4096 + 5 мельче): видеопамять 632 -> 158 МБ, в
  `.fres` 85 -> 53 МБ (LZ4 поверх блоков), предзагрузка сцены 1.2 с; PSNR 53-70 dB (цвет,
  альфа, нормали). Кук 4096x4096 `normal` - ~12 с (16 потоков), `fast` - ~4.5 с; кодек
  собирается с `-O2` и в Debug.
- Тесты: EngineTests `TextureCodec` (раскладка режимов, качество по картинкам, точная
  альфа, half, BC6H), RenderTests `TextureCompression` (GL + D3D12: распаковка на CPU ==
  аппаратной до бита - случайные блоки всех 8 режимов BC7 и режима 11 BC6H; путь CPU при
  другом порядке строк; мипы до 1x1; ответ `GetTextureFormatSupport` == формат, которым
  загрузчик залил текстуру), EngineTests `IO` (запрос без устройства, распаковка без него).
- Пока нет: двухобластных режимов BC6H (1-10), сжатия атласов спрайтов / шрифтов /
  текстур внутри `.fmesh` (пекутся RGBA8), BC5 для нормалей, ASTC / ETC2 (Android,
  мобильный web), BC6H со знаком.

### UV convention для `Sprite::uvRect` / `Image.uvRect` / glyph UV

**Принцип: engine-wide UV всегда top-down. Flip - только на device boundary.**

- Все UV-writers (Tileset, Fire2DAtlasc, Fire2DFontc, AtlasCooker, ручное
  procedural) пишут в **top-down V** (PNG-natural, row 0 = top).
- SpriteBatch / SDFTextBatch проверяют `device->IsYFlipped()` (cached в
  `m_NeedsVFlip` на init) и применяют `gl.v = 1 - top_down.v` ТОЛЬКО когда
  backend требует.
- **GL/GLES backend** → flip-on-upload в RHI → `IsYFlipped()=true` → batch
  компенсирует.
- **Vulkan/D3D/Metal backend** → texture хранится top-down напрямую →
  `IsYFlipped()=false` → batch передаёт `uvRect.y` без изменений.

Это значит: porting engine на новый backend = установить `IsYFlipped()` в
`false` (и убрать flip-on-upload из RHI). User-level code и asset pipeline
не трогаются.

```cpp
// Sprite atlas 96×96, cells 32×32 (3×3). Хочу bottom row, cell (0, 2):
//   PNG pixel rect: (0, 64)..(32, 96)
//   top-down V: y=64/96=2/3 (top edge of cell), height=32/96=1/3
sprite.uvRect = { 0.0f, 2.0f/3.0f, 1.0f/3.0f, 1.0f/3.0f };
```

Соответствующие UV-writers:
- `Tileset::DefineFromGrid(col, row, ...)` - `row * tw / h` (top-down) ✓
- `Fire2DAtlasc` (sprite atlas baker) - `uvY = p.y * invH` ✓
- `Fire2DFontc` (font glyph baker) - `v0 = p.y * invH` ✓
- Procedural / user code - пишет напрямую в top-down ✓

**Low-level `Mesh::Vertex.uv` - в соглашении текстур БЭКЕНДА.** `Primitives::Quad`
(и полноэкранный квад post-fx/blit/present, он строится им же) ставит V по
устройству: GL (`IsYFlipped`) - `v = 0` внизу, D3D12 - вверху. Текстура на
квадре стоит прямо, полноэкранный проход сэмплит render target своим `i.uv` без
переворота на любом бэкенде. Свой raw-меш с UV: пиши top-down и переворачивай
при `IsYFlipped()` (так делают `.fmesh` и `Primitives::Lit*`).

Резюме: **high-level user-facing UV (Sprite/Image/Text) = top-down**;
**low-level raw mesh UV = соглашение бэкенда** (`Primitives::Quad` делает сам).

**Экранные UV в шейдерах** (инжектит Fire2DShaderc по ссылке на имя):
`ClipToScreenUV(clip)` - из clip-позиции VS, `(0,0)` = левый НИЖНИЙ угол на любом
бэкенде (как координаты движка); `ScreenToTargetUV(uv)` / `TargetToScreenUV(uv)` -
переход к UV render target'а (`_SceneColor`, `_CameraDepthTexture`, `_MainTex`
полноэкранного прохода), у D3D12 строка 0 таргета - верх кадра (DXIL собирается с
`FIRE2D_UV_STARTS_AT_TOP`, аналог Unity `UNITY_UV_STARTS_AT_TOP`). Рефракция:
`_SceneColor.Sample(s, ScreenToTargetUV(ClipToScreenUV(i.clip) + off))`; post-fx в
мир: `ScreenUv = TargetToScreenUV(i.uv)`. Голое `clip.xy / clip.w * 0.5 + 0.5`
работает только на GL.

Fire2DTexc CLI:
```
Fire2DTexc --input <png|jpg|tga|bmp|hdr> --output <name.ftex>
           [--mipmaps] [--srgb] [--premul]
           [--single-channel] [--filter <nearest|linear>]
           [--compression <auto|none|bc7|bc6h>] [--platform <windows|linux|web|android>]
           [--quality <fast|normal|slow>]
           [--flip-y]          # сжатым блокам - порядок строк снизу вверх (GL)
           [--verbose]
```

### Fire2DPackc CLI (для отладки)

```
Fire2DPackc --input <dir> [--input <dir> ...] --output <file.fres>
            [--external] [--name <logical>] [--codec lz4|raw]
            [--exclude-ext <.ext>] [--strip-ext <.ext>] [--verbose]
```

### Манифест предзагрузки - `IO::AssetManifest` (кодом или `.manifest` / `.fam`)

Манифест - список (asset path + type + group + priority + опции) для предзагрузки
в кэш: дальнейшие `Assets::LoadX` мгновенные (cache-hit), без stutter'ов
mid-gameplay. Один тип `IO::AssetManifest` (`IO/AssetManifest.h`), два источника,
можно смешивать:

```cpp
// Кодом - из тех же данных, по которым ассеты потом возьмёт сцена (таблица
// материалов, список уровня, конфиг), и с теми же TextureOptions:
IO::AssetManifest m;
m.Model("fres://Models/Ship")
 .Texture("fres://Models/Tex/hull", repeatMips)          // параметры потребителя
 .Audio("fres://Music/Stage1").Group("music")             // Priority/Group - последней записи
 .Font("fres://Fonts/Hud", 32.0f).Priority(10);
m.Load("fres://extra");                                   // + записи .fam (добавляются)
m.Preload();                                              // сразу, или фоном (ниже)
// + Shader / SpriteAtlas / Sprite / Raw / Add(Entry); Entries(), Clear()
```
- `Entry`: `type`, `path` (ключ кэша ровно как его запросит игра - `fres://...`),
  `group`, `priority` (выше - раньше), `fontPixelSize`, `textureOptions`.
- `Load(uri)` - запечённый `.fam`: VFS, при промахе файл на диске; false - нет файла
  или битый (записи не добавляются). `Preload(group)` -> `{ loaded, failed, total }`.
- Кодом удобнее, когда список выводится из данных игры: нет второго списка, который
  расходится с кодом (Showcase: текстуры - из таблицы материалов аватара; файл
  грузил лишнюю 87-МБ текстуру, которую ни один материал не брал).
- **HARD BREAK (2026-11)**: `IO::ManifestLoader` (только из файла) удалён ->
  `IO::AssetManifest`: `Load` то же, `Preload` возвращает `PreloadResult`, записи -
  `Entry` с `std::string` и `TextureOptions` (вместо `textureFlags`).

`.manifest` - тот же список файлом: запекается `Fire2DManifestc` и кладётся в
.fres наравне с обычными ассетами. Shortcut `Assets::PreloadManifest("fres://main")`
= `Load` + `Preload`.

Source `.manifest` (text):
```
// Тип "<path>" [key=value ...]
texture "Sprites/Player"   group=gameplay priority=10
texture "Sprites/Enemy"    group=gameplay
font    "SegoeUI"          pixel_size=64 group=ui priority=20
audio   "Audio/laser"      group=sfx
shader  "Sprite"
model   "Models/Ship"      group=gameplay        // Assets::LoadModel
// Types: texture | font | audio | shader | raw | spriteatlas | sprite | model
// Options: priority=<int>, group=<ident>, pixel_size=<float>
//          texture: wrap=repeat|clamp, mipmaps=true|false, filter=nearest|linear
```
- **Параметры текстуры** - те, с которыми её загрузит потребитель: кэш по пути,
  параметры решает первая загрузка (модели берут свои текстуры `wrap=repeat
  mipmaps=true`). Хранятся в `ManifestEntry::textureFlags` (`ManifestTextureFlags`;
  бывший `reserved0` - старые `.fam` совместимы), `IO::ManifestTextureOptions(flags)`.
- **Ключи записей** манифеста из `.fres` - с `fres://` (`"Sprites/Player"` ->
  `"fres://Sprites/Player"`, как ассет запросит игра); у манифеста с диска - как
  записаны. Раньше preload клал в кэш под ключом без префикса и не ускорял ничего.

CMake (через `fire2d_add_manifest` + дефолтный STRIP_EXT `.fam`):
```cmake
fire2d_add_manifest(TARGET     DemoX
                    ASSET      assets/main.manifest
                    OUTPUT_DIR "${_cooked}")
# В fire2d_add_pack EXCLUDE_EXT добавь .manifest (source) - в .fres
# попадает только cooked .fam.
```

Runtime:
```cpp
Assets::MountFres("DemoX.fres");
Assets::PreloadManifest("fres://main");           // все entries
Assets::PreloadManifest("fres://main", "gameplay"); // только эта группа
LoadScene(std::make_unique<MyScene>());
```

`PreloadManifest` сортирует entries по priority desc, вызывает соответствующий
`Assets::LoadX` для каждого type. Возвращает кол-во успешно загруженных.

#### Async preload + progress bar

Для loading-сцен с прогресс-баром (чтение + распаковка + декод worker'ами,
GPU upload на main thread) - `IO::AsyncManifestLoader`. **Loader держит
загруженное (strong-ref), пока жив** - кэш AssetManager слабый; сцена загрузки
уничтожается ДО `OnLoad` следующей, поэтому loader живёт в приложении:

```cpp
class Game : public Application {
    void OnInit() override {
        Assets::MountFres("Game.fres");
        m_Preload.Begin("fres://main", /*group=*/{}, /*callback=*/{});   // .fam
        // или кодом: IO::AssetManifest m; m.Model(...).Texture(...); m_Preload.Begin(m, {}, {});
        LoadScene(std::make_unique<LoadingScene>(m_Preload));   // отдаёт ссылку драйверу
    }
    IO::AsyncManifestLoader m_Preload;   // держит ассеты до MainScene (ReleaseAssets - раньше)
};
// LoadingDriver::OnUpdate (объект LoadingScene):
m_Loader.Tick(1);                                       // одна заливка в GPU за кадр
m_FillRt->sizeDelta.x = m_FullW * m_Loader.ProgressFraction();
if (m_Loader.IsDone()) GetScene()->GetApplication()->LoadScene(std::make_unique<MainScene>());
```
- Текстуры - с параметрами записи (`wrap`/`mipmaps`/`filter`).
- **Модели** - прочитаны, распакованы и разобраны worker'ом (`IO::ReadModelData`;
  `AssetManager::LoadModel(path, data)`: на main только буферы и материалы), и
  **последними**: их внешние текстуры - отдельные записи манифеста, к установке
  модели они уже в кэше (тот же объект).
- Большие ассеты (текстура 4096x4096 с мипами - 87 МБ в `.fpck`) - выигрыш в разы:
  распаковка параллельно на всех ядрах. Showcase: 2.75 с синхронно -> 1.4 с фоном
  под анимированным экраном загрузки.

Архитектура:
- ThreadPool из N workers (hw_concurrency - 1 по умолчанию).
- Worker для каждой entry: `VFS.ReadAsset` (включая LZ4 decompress) + разбор в данные
  ассета: текстура - `IO::ReadTextureOrImage` (запечённая - без копии уровней, картинка -
  stb_image) и `Texture::PrepareData` (распаковка того, что устройство не читает);
  модель - `ReadModelData`, шрифт - `ReadFontData`, атлас / спрайт -
  `ReadSpriteAtlasData` / `ReadSpriteData`, шейдер - `ReadShaderData`, звук -
  `ReadAudioClipOrSource` + `AudioClip::Create`.
  Результат → main-thread queue под mutex.
- `Tick()` на main thread: drain queue, создание из данных (`Texture::Create` - только
  заливка, `Font::Create`, `LoadModel(path, data)`, `LoadSpriteAtlas(path, data)`,
  `Shader::Create`), install в AssetManager-кэш через `Cache*` методы.
- Разбор и распаковка - без глобального состояния stb (DecodePng thread-safe). FpckReader::ReadEntry - const. `FresMount::EnsureFpckOpen`
  защищён mutex'ом для cold-load конкуренции.

`AsyncManifestLoader` API: `Begin(manifest, group, cb)` (манифест копируется) /
`Begin(uri, group, cb)` (`.fam`), `Tick(maxItems=4)`,
`IsDone()`, `ProgressFraction()`, `Loaded()/Failed()/Total()`, `Cancel()`,
`ReleaseAssets()`. Тесты: EngineTests `Manifest` (сборка кодом, кук настоящим
Fire2DManifestc, флаги, ключи `fres://`, Load добавляет к собранному), RenderTests
`AsyncManifest` (манифест кодом: модель последней с текстурой из кэша, удержание
дольше кадра, `ReleaseAssets`).

Layout `.fam` (F2DM blob): ManifestHeader (28 B) + ManifestEntry[N] (24 B
каждая, с type/priority/path/group/textureFlags/fontPixelSize fields) + StringPool (UTF-8,
deduped группы). Спека - `Fire2D/IO/Manifest/`.

### Fire2DManifestc CLI

```
Fire2DManifestc --input <file.manifest> --output <out.fam> [--verbose]
```

### `.spriteatlas` / `.fsa` - bin-packed sprite atlas

Несколько source PNG'ов запекаются Fire2DAtlasc'ом в один атлас (через
stb_rect_pack). Получается пара:
- `<name>.fsa` (F2DA blob) - sprite info: UV rect, pixelSize, pivot для каждого
- `<name>_atlas.ftex` (F2DT blob) - RGBA8 атласная картинка

Все спрайты внутри одного атласа = одна texture = **один draw call** на
SpriteBatch. Это и есть смысл атласа.

Source `.spriteatlas` (text):
```
spriteatlas "shapes" {
    padding   2        // px gutter между sprites
    extrude   0        // edge-bleed N px наружу (pixel-art flicker fix; см. ниже)
    inset     true     // half-texel inset UV (выключай для pixel-art)
    max_size  2048     // max side атласа
    filter    nearest  // фильтр текстуры атласа, запекается в .ftex (nearest | linear;
                       // без него решает загрузчик). Пиксельному шрифту поверх атласа - nearest

    // Опционально: default pivot для всех sprites (0..1, Y вверх).
    // Без него - 0.5 0.5 (центр). Bottom-center = 0.5 0.0 - типично для
    // персонажей в платформере (origin = "ступни").
    default_pivot 0.5 0.0

    // Вариант 1 - auto-scan: берёт все .png/.jpg из source dir
    source "AtlasSrc/"

    // Вариант 2 - explicit list (с опциональным inline pivot после path):
    sprite "Button"  "Sprites/button.png"
    sprite "Icon_HP" "Sprites/hp.png"   pivot 0.5 1.0   // top-center

    // Per-sprite override по имени (работает и с source-scanned, и с
    // explicit). Удобно когда большинство sprite'ов берётся через source,
    // а пара штук требует особого pivot'а.
    pivot "Logo" 0.5 0.5
}
```

**Priority при resolve pivot'а**: inline (`sprite "n" "p" pivot X Y`) →
named override (`pivot "n" X Y`) → `default_pivot` → встроенный 0.5 0.5.

#### Готовый атлас: одна картинка + описание спрайтов (Unity Sprite Mode: Multiple)

Когда спрайты уже лежат на одном листе (itch.io-паки, экспорт Aseprite/
TexturePacker), лист не режут на файлы - описывают прямоугольники в `.spriteatlas`.
Координаты - **пиксели листа, (0,0) = левый ВЕРХНИЙ угол** (как в PNG/Aseprite):
```
spriteatlas "hero" {
    image "hero_sheet.png"                       // путь от .spriteatlas
    inset false                                  // pixel-art
    default_pivot 0.5 0.0
    sprite "idle" rect 0 0 32 32                 // x y w h
    sprite "hit"  rect 32 0 32 32 pivot 0.5 0.1
    // Нарезка сеткой (Unity Grid By Cell Size): клетки слева направо, сверху
    // вниз, имена <prefix>_<номер клетки> с 0. Полностью прозрачные клетки
    // пропускаются, номер остальных не сдвигается (run_5 - всегда 6-я клетка).
    grid "run" 32 32  offset 0 32  spacing 0 0  count 6  pivot 0.5 0.0
    //               [keep_empty] - оставить и пустые клетки
    pivot "run_3" 0.5 0.2                        // точечный override (сильнее pivot сетки)
}
```
- **`repack false` (дефолт)** - лист идёт в атлас КАК ЕСТЬ (`<name>_atlas.ftex` =
  картинка, UV по прямоугольникам). Нельзя смешивать с `sprite "n" "file.png"`/
  `source` и нельзя `extrude` (у готового листа нет зазора) - громкая ошибка с
  подсказкой.
- **`repack true`** - нарезанные куски упаковываются заново как отдельные
  картинки: работают `padding`/`extrude`, можно добавить `sprite "n" "file.png"` и
  `source` - всё в один атлас. Для Linear-фильтра/скейла без щелей - `repack true` +
  `extrude 1`.
- Runtime тот же: `Assets::LoadSpriteAtlas("fres://hero")`, `GetSprite("hero/run_2")`.
- Ошибки сборки: прямоугольник за границей листа, сетка без единой клетки, сетка
  из пустых клеток, `rect`/`grid` без `image`, **дубль имени спрайта** в атласе
  (любой режим - раньше молча побеждал последний).
- `fire2d_add_assets` не пакует лист из `image "..."` отдельной текстурой (он уже
  в атласе) - `.meta pack skip` не нужен.

Сборка атласа (разбор, нарезка, упаковка) - библиотека `Fire2DAtlasBuild`
(`tools/Fire2DAtlasc/src/AtlasBuild.{h,cpp}`): её же линкует Fire2DFontc для
глифов шрифта из атласа (`atlas { }` - см. "Шрифты и текст").

**Зависимости (depfile)**: Fire2DAtlasc пишет прочитанные картинки и папки `source`
(рекурсивно) - перерисованный, добавленный или удалённый кадр перекукивает атлас
(раньше кук зависел только от самого `.spriteatlas`, и правка кадра оставляла
старый атлас до ручного ребилда).

Pivot читает `AtlasSprite::pivot`. `SpriteRenderer::SetSprite(atlasSprite)`
автоматически выставит `origin = sprite.pivot` - SpriteBatch использует его
как привязку quad'а к `transform.position`. UI Image (`Image::SetSprite`)
**игнорирует** sprite pivot - Canvas-positioning идёт через `RectTransform.pivot`
(Unity-equivalent).

CMake:
```cmake
fire2d_add_spriteatlases(TARGET     DemoX
                          SOURCE_DIR assets
                          OUTPUT_DIR "${_cooked}"
                          EXCLUDE    "AtlasSrc/")  # не паковать source отдельно
# Default STRIP_EXT в fire2d_add_pack включает .fsa и .ftex →
# entries в .fres: "shapes" (.fsa) и "shapes_atlas" (.ftex stem).
# .fsa внутри ссылается на "shapes_atlas" как texture path.
```

Runtime (Unity-style - атлас implicit, sprite по имени):
```cpp
// 1. Атлас preload'ится через manifest либо LoadSpriteAtlas один раз -
//    его sprite'ы auto-регистрируются в глобальном sprite registry.
// 2. Использование без знания об атласе:
const AtlasSprite* spr = Assets::GetSprite("circle");   // O(1) lookup
image->SetSprite(*spr);          // shortcut: texture + uvRect
sr->SetSprite(*spr);             // SpriteRenderer: + origin = sprite.pivot
```

Sprite имена **flat** (Unity-equivalent - `mySprite.name`). Дубликат имени
из двух разных атласов: warning + last-win override (отвечает разработчик).

Если хочется явный доступ к атласу:
```cpp
auto atlas = Assets::LoadSpriteAtlas("fres://shapes");
const AtlasSprite* spr = atlas->GetSprite("circle");     // O(1) внутри одного атласа
auto tex = atlas->AtlasTexture();
```

**Данные атласа и спрайта** - как у остальных ассетов: `SpriteAtlas` о файлах не знает.
```cpp
IO::SpriteAtlasData data;   // texturePath (stem "<name>_atlas") + sprites (IO::SpriteRect:
                            // name, uvRect top-down, width/height в пикселях, pivot)
IO::ReadSpriteAtlasData(bytes.data(), bytes.size(), data, &error);
std::vector<uint8_t> file = IO::WriteSpriteAtlasData(data);              // Fire2DAtlasc пишет так
auto atlas = Graphics::SpriteAtlas::Create(data, Assets::LoadTexture("fres://" + data.texturePath));

IO::SpriteData sprite;      // отдельный спрайт: name, texturePath ("<name>_image"), width/height, pivot
IO::ReadSpriteData(bytes.data(), bytes.size(), sprite, &error);          // WriteSpriteData - Fire2DSpritec
Assets::Current()->LoadSprite(path, sprite);                             // текстура + реестр
```
- Файлы (`IO/Sprite/`): `SpriteRect.h`, `SpriteAtlasData.h`, `SpriteData.h`,
  `SpriteAtlasSerialization.h` / `SpriteSerialization.h` (чтение/запись - единственные места,
  знающие `.fsa` / `.fspr`; только заголовки), `Layout/` (`FsaHeader`, `FsaSpriteEntry`,
  `FsprHeader` - байты файлов).
- Чтение проверяет магию, версию, таблицу и что каждая строка лежит в пуле; `IsValid` -
  путь текстуры, имена есть и не повторяются (Fire2DAtlasc ловит дубли и раньше).
- `AssetManager::LoadSpriteAtlas(path, data)` / `LoadSprite(path, data)` - из уже
  прочитанных данных (async preload разбирает их на рабочем потоке).
- **HARD BREAK (2026-11)**: `SpriteAtlas::FromMemory` удалён -> `IO::ReadSpriteAtlasData` +
  `SpriteAtlas::Create(data, texture)` (по пути - `Assets::LoadSpriteAtlas`, текстуру грузит
  он); `IO/SpriteAtlas/{Fsa, FsaHeader, FsaSpriteEntry}.h` и `IO/Sprite/{Fspr, FsprHeader}.h` ->
  `IO/Sprite/` (`SpriteAtlasSerialization.h` / `SpriteSerialization.h` с `kFsaBinaryMagic` /
  `kFsprBinaryMagic`, раскладка - `Layout/`). Запечённые атласы и спрайты байт в байт прежние.

`AtlasSprite` = info-only struct: `shared_ptr<Texture> + Rect uvRect +
Vec2 pixelSize + Vec2 pivot`. Не путать с `Graphics::Sprite` (render-instance
с position/rotation/color).

UV получает **half-texel inset** по умолчанию (`inset true`) - сужает выборку
на 0.5 texel'а внутрь, защита от texel-bleeding между sprites при Linear-
фильтрации/zoom'е. `padding` (gutter между sprites) - отдельный конфиг.

**Pixel-art / flicker на кромках - `extrude` (edge bleed).** `padding`
оставляет вокруг спрайта прозрачный зазор; при sub-pixel позиции, scale,
Linear-фильтре или mip'е сэмплер читает чуть за UV-границей и хватает этот
прозрачный (или соседний) texel → мигающая окантовка/щель. `extrude N`
**размножает N краевых пикселей спрайта наружу** в gutter (clamp-to-edge,
включая углы); UV по-прежнему строго на спрайте, но выборка за границей
попадает в копию кромки. Footprint спрайта = `w + 2*extrude + padding`.

| Контент | Рецепт |
|---|---|
| Pixel-art (Nearest) | `inset false` + `extrude 1` (2 при сильном upscale) |
| Smooth/Linear, scale/rotate | `extrude 1..2` (лучше чем `inset` - не обрезает кромку) |
| Static UI, без zoom | дефолт (`inset true`, `extrude 0`) ок |

`extrude 0` (default) - байт-в-байт старое поведение, нулевой overhead.
Half-texel `inset` и `extrude` ортогональны; с `extrude` inset обычно не
нужен (bleed решает ту же задачу без обрезки крайних рядов пикселей).

В manifest для preload:
```
spriteatlas "shapes" group=ui priority=15
```

### Fire2DAtlasc CLI

```
Fire2DAtlasc --input <file.spriteatlas>
             --output-fsa     <out.fsa>
             --output-texture <out_atlas.ftex>
             [--texture-uri <stem>]   default = stem of --output-texture
             [--depfile <path>]       Make-style зависимости (CMake DEPFILE)
             [--verbose]
```

### `.sprite` / `.fspr` - standalone single sprite

Для sprite'ов которые **не помещаются в атлас** (большие боссы, фоны,
unique-art) - `.sprite` declaration source, аналог `.font`/`.spriteatlas`,
но описывает один image + sprite metadata (pivot, имя). Bake'ится
Fire2DSpritec'ом в пару `.ftex` (image data) + `.fspr` (metadata).

Source `.sprite`:
```
sprite "Hero" {
    source  "Hero.png"        // path relative to .sprite
    pivot   0.5 0.0           // 0..1, Y-up; default 0.5 0.5

    // Texture bake options (те же что у Fire2DTexc):
    mipmaps true              // default false
    srgb    false             // default false
    premul  false             // default false (умножить RGB×A)
    flip_y  true              // default true (engine convention)
}
```

CMake:
```cmake
fire2d_add_sprite (TARGET DemoX ASSET assets/Hero.sprite)
# или recursive:
fire2d_add_sprites(TARGET DemoX SOURCE_DIR assets/StandaloneSprites/)
```

В .fres после default STRIP_EXT (`.fspr` теперь тоже стрипается):
- `Hero` ← `.fspr` (metadata)
- `Hero_image` ← `.ftex` (image, "_image" suffix защищает от collision'а
  stem'ов; аналог `_atlas` у атласов)

Runtime:
```cpp
// Preload через manifest:
//   sprite "Hero" group=gameplay priority=10
Assets::PreloadManifest("fres://main");
// или явно:
Assets::LoadSprite("fres://Hero");

// Использование - идентично атласному sprite'у:
const AtlasSprite* spr = Assets::GetSprite("Hero");   // имя из .sprite block
sr->SetSprite(*spr);                                   // texture + uvRect + origin

// Под капотом LoadSprite читает .fspr → LoadTexture("fres://Hero_image") →
// строит AtlasSprite { texture, uv=(0,0,1,1), pixelSize, pivot } →
// регистрирует под именем "Hero" в global registry.
```

`.fspr` (56 B header + string pool): `Fire2D/IO/Sprite/Layout/FsprHeader.h`, читает и пишет
`IO/Sprite/SpriteSerialization.h` (`IO::SpriteData`, см. "Данные атласа и спрайта").
Manifest type: `ManifestAssetType::Sprite = 7`.

### Fire2DSpritec CLI

```
Fire2DSpritec --input <file.sprite>
              --output-texture <out.ftex>
              --output-fspr    <out.fspr>
              [--texture-uri <stem>]   default = stem of --output-texture
              [--verbose]
```

### `.fsnd` - запечённый звук (Fire2DSoundc)

Исходники `.wav/.ogg/.flac/.mp3` из `assets/` `fire2d_add_assets` автоматически
пекёт в `.fsnd`: тул один раз декодирует, обрабатывает, кодирует и кладёт рядом
всё, что рантайму нужно заранее (частота, каналы, длина, петля, способ загрузки).
Runtime-URI без расширения: `assets/Sfx/Laser.wav` → `fres://Sfx/Laser`.

```
// assets/Sfx/Laser.wav.meta - все ключи опциональны
codec       qoa        // pcm16 | qoa | vorbis   (default: vorbis для .ogg, иначе qoa)
load        decompress // decompress | compressed | stream (default: <10с / <60с / длиннее)
mono        true       // свести в моно (половина памяти; 3D-звук всё равно моно)
sample_rate 22050      // ресемплинг (sinc движка)
trim        true       // срезать тишину по краям (порог trim_db, default -60 dBFS)
normalize   -1         // пик после обработки, dBFS
loop_start  12.48      // петля в секундах; без них - из WAV smpl / Ogg LOOPSTART+LOOPLENGTH
loop_end    40.0
no_loop     true       // игнорировать петлю исходника
```

**Кодеки** (`IO::SoundCodec`): `pcm16` (1:1, UI-клики), `qoa` (Quite OK Audio,
~5:1, 3.2 бит/сэмпл, декод копеечный, seek по кадрам - дефолт), `vorbis` (~10:1,
stb_vorbis; v1 - только `.ogg`-исходник **как есть**, без перекодирования и потери
поколения; обработка mono/trim/rate/normalize с vorbis - ошибка, бери qoa).

**Способ загрузки** (`AudioClipLoadType`, Unity AudioClipLoadType):

| load | В RAM | CPU при игре |
|---|---|---|
| `decompress` (DecompressOnLoad) | PCM16, в частоте микса | ноль |
| `compressed` (CompressedInMemory) | сжатый .fsnd | декод на голос (родная частота + ресемплинг голосом) |
| `stream` (Streaming) | v1 = как compressed | то же; чтение с диска кусками - позже, без перекука |

**Петля**: интро + зацикленная часть (`AudioClip::loopStart/loopEnd`, кадры).
Зацикленный голос с loopEnd прыгает на loopStart; без loop клип играет целиком.
Тул читает петлю из WAV-чанка `smpl` и Ogg-тегов `LOOPSTART`/`LOOPLENGTH`/`LOOPEND`
(RPG Maker), `.meta` перекрывает. Обрезка тишины сдвигает петлю, ресемплинг масштабирует.

Обработка (порядок): mono → trim → sample_rate → normalize. CMake low-level:
```cmake
fire2d_add_sound (TARGET DemoX ASSET assets/Music/Stage1.ogg LOAD stream LOOP_START 12.48)
fire2d_add_sounds(TARGET DemoX SOURCE_DIR assets/Sfx CODEC qoa MONO)   # опции ко всем
# Опции: CODEC LOAD SAMPLE_RATE NORMALIZE TRIM_DB LOOP_START LOOP_END + флаги MONO TRIM NO_LOOP
```

**Данные звука (`IO::AudioClipData`) - как в Unity, `AudioClip` о файлах не знает:**
```cpp
IO::AudioClipData data;   // кодек, loadType, каналы, частота, frameCount, петля, поток кодека
IO::ReadAudioClipData(std::move(fileBytes), data, &error);   // запечённый: поток без копии
IO::ReadAudioClipOrSource(std::move(bytes), data, &error);   // + исходник wav/ogg/mp3/flac (dev)
std::vector<uint8_t> file = IO::WriteAudioClipData(data);    // Fire2DSoundc / CookSound - в файл
auto clip = AudioClip::Create(std::move(data), Audio::Current()->SampleRate());
```
- `AudioClip::Create`: DecompressOnLoad - распаковка в PCM16 (частота - target);
  сжатые клипы забирают данные целиком (`clip->CompressedData()`, голоса декодируют сами).
- Файлы (`IO/Sound/`): `AudioClipData.h`, `AudioClipSerialization.h` (чтение/запись -
  единственное место, знающее `.fsnd`; только заголовки), `SoundCodec.h`,
  `SoundLoadType.h`, `SoundCook.h`, `Layout/` (`FsndHeader`, `SoundFlags` - байты файла).
- Раскладка: `FsndHeader` (64 B, magic `F2SN`) + поток кодека в родном виде (PCM16 LE /
  полный `.qoa` / полный `.ogg`); чтение проверяет каналы, частоту, длину, поток, петлю.
- Кодеки - vendored `Fire2DSoundCodec` (QOA + stb_vorbis; общий для движка и тула).
- Исходник без запекания (`Assets::LoadAudioClip("assets/x.wav")` с диска) тоже грузится -
  dev-итерация через `CookSound` (PCM16, DecompressOnLoad; петля - из WAV `smpl` / Ogg-тегов).
- **HARD BREAK (2026-11)**: `AudioClip::FromFile / FromMemory / FromBytes`, `EncodedBlob()`,
  `IO::FsndView / ParseFsnd` (`IO/Sound/Fsnd.h`) удалены -> `IO::ReadAudioClipOrSource` +
  `AudioClip::Create` (по пути - `Assets::LoadAudioClip`), `CompressedData()`;
  `SoundCookResult::fsnd / header` -> `data` (`IO::WriteAudioClipData(r.data)` - байты файла).
  `FromPCM` / `MakeSineBeep` остались. Запечённые звуки байт в байт прежние.

```
Fire2DSoundc --input <file> --output <out.fsnd>
             [--codec pcm16|qoa|vorbis] [--load decompress|compressed|stream]
             [--mono] [--sample-rate <Hz>] [--trim] [--trim-db <dBFS>]
             [--normalize <dBFS>] [--loop-start <sec>] [--loop-end <sec>] [--no-loop]
             [--verbose]                  # размеры, сжатие, SNR QOA
```

**Кук в памяти - `IO::CookSound`** (`Fire2D/IO/Sound/SoundCook.h`, часть движка):
тот же конвейер без внешнего процесса - для редакторов и тулов, которые пекут сами
(импорт ассета, экспорт уровня, превью "как в игре"). Fire2DSoundc - CLI поверх
неё (тул собирает `SoundCook.cpp`, `Resampler.cpp` и реализацию miniaudio движка -
одна конфигурация miniaudio, без линковки движка).
```cpp
IO::SoundCookOptions o;                    // поля = ключи .meta / флаги CLI
o.load = IO::SoundLoadType::Streaming;
o.loopStartSec = 12.48;                    // интро, дальше петля до конца
IO::SoundCookResult r = IO::CookSound(bytes.data(), bytes.size(), o);
if (r.ok) clip = AudioClip::Create(r.data);           // r.data - частота/петля/кодек; WriteAudioClipData - файл
else      FIRE2D_WARN(r.error);
// Имена для текстовых настроек: SoundCodecName / SoundLoadTypeName, ParseSoundCodec / ParseSoundLoadType
```

### Sprite Animation (code-only в v1)

`Graphics::SpriteAnimation` - список frame'ов (sprite-имя + duration) +
LoopMode (Once | Loop | PingPong). Резолв sprite'ов через global registry
на каждом frame-swap'е (Assets::GetSprite).

`SpriteAnimator` - Component, auto-обнаруживает sibling `Image` (UI) ИЛИ
`SpriteRenderer` (world) на том же GameObject. Image имеет приоритет.

```cpp
// Создание (code-only - нет .spriteanim файла пока):
auto anim = Graphics::SpriteAnimation::FromNames(
    { "run_01", "run_02", "run_03", "run_04" },
    /*fps=*/12.0f,
    Graphics::AnimationLoopMode::Loop);

// Per-frame durations - если нужны разные:
// auto anim = Graphics::SpriteAnimation::FromFrames({{"a", 0.2f}, {"b", 0.5f}});

// Использование:
auto* go = Instantiate<GameObject>();
go->AddComponent<UI::Image>();  // или SpriteRenderer
auto* sa = go->AddComponent<SpriteAnimator>();
sa->Play(anim);
sa->speed = 2.0f;             // ускорить
sa->speed = -1.0f;            // reverse - проигрывать в обратную сторону
                              // (ходьба "спиной вперёд" при движении против facing'а)
sa->onComplete = []{ ... };   // для Once: callback на конце
sa->onCompleteEveryLoop = true; // для Loop/PingPong: на каждом цикле
```

Логика advance'а:
- `m_Time += dt * speed` каждый OnUpdate
- Когда `m_Time >= frames[m_FrameIdx].duration` → переход на след. frame
  по LoopMode (вычитает duration → может перешагнуть несколько frame'ов
  за один dt)
- На каждый swap'е: lookup `Assets::GetSprite(frame.spriteName)` →
  `target->SetSprite(*spr)`. Если sprite не в registry - silent skip
  (попробуем след. кадр)

API:
- `Play(anim)` - reset cursor + autoplay первого frame
- `Pause() / Resume() / Stop()`
- `IsFinished()` - true только для Once после последнего frame
- `CurrentFrame()` / `ElapsedTime()` / `Animation()` - accessors

Format `.spriteanim` → `.fan` НЕ реализован в v1. Если понадобится
manifest preload анимаций - добавим как separate phase.

### Animator - Unity-style FSM поверх SpriteAnimator

`Animator` - компонент с state-machine: states (каждый - `SpriteAnimation`),
transitions с predicate-conditions, типизированные parameters
(Float / Bool / Int / Trigger). Драйверит sibling `SpriteAnimator`
(вызывает `Play()` на смене state'а) - не дублирует frame-advance логику.

```cpp
auto idle = Graphics::SpriteAnimation::FromNames({"idle"},                1.0f);
auto walk = Graphics::SpriteAnimation::FromNames({"walk_01","walk_02"},   6.0f);
auto jump = Graphics::SpriteAnimation::FromNames({"jump"},                1.0f);

go->AddComponent<SpriteAnimator>();                 // обязательно
auto* fsm = go->AddComponent<Animator>();

fsm->AddState("idle", idle);
fsm->AddState("walk", walk);
fsm->AddState("jump", jump);
fsm->SetDefaultState("idle");

// Условные transitions по параметрам.
fsm->AddTransition("idle", "walk",
    [](const Animator& a) { return a.GetFloat("speed") > 0.1f; });
fsm->AddTransition("walk", "idle",
    [](const Animator& a) { return a.GetFloat("speed") <= 0.1f; });

// Any-state transition (from = "") - стреляет из любого state'а.
// Хорошо для одноразовых событий типа "получил удар", "умер".
fsm->AddTransition("", "jump",
    [](const Animator& a) { return a.GetTrigger("jump"); });

// Exit-time transition - ждёт пока state не отыграет N% длительности.
// Удобно чтобы attack-анимация всегда доигрывалась до конца.
fsm->AddTransitionAfter("jump", "idle", /*exitTime01=*/1.0f);

// State callbacks (optional) - SFX, particles на enter/exit.
fsm->SetOnEnter("jump", []{ Audio::PlayOneShot(jumpSfx); });

// В игровом OnUpdate:
fsm->SetFloat("speed", std::abs(velocity.x));
if (Input::IsKeyPressed(Key::Space)) fsm->SetTrigger("jump");
```

**Parameters:** Float / Bool / Int - обычные KV-store. **Trigger** -
auto-reset bool: `SetTrigger("jump")` ставит флаг, любой fire'нувший
transition его съест (Unity-style). Это удобно чтобы триггерить
discrete-события без race condition'ов "успел ли transition прочитать
до того как пользователь сбросил".

**Transition priority:** проверяются в порядке добавления; первый
удовлетворённый fires. Any-state transitions (from="") и from-current
mixed в одном списке - любой может выиграть, кто первый прошёл условия.

**Lifecycle:**
- `OnStart` (см. ниже Component lifecycle) - resolves sibling SpriteAnimator,
  входит в `m_DefaultState`.
- `OnUpdate` - advance `m_StateTime`, eval transitions.
- На transition: `OnExit` старого state'а → `Play()` на SpriteAnimator
  с новой анимацией → `OnEnter` нового state'а. Все triggers consumed.

Файлы: `Scene/Animator.h`, `Scene/AnimatorState.h`, `Scene/AnimatorTransition.h`,
`src/Scene/Animator.cpp`.

### Tween - DOTween-style ease/move/fade

Factory functions в `Fire2D::Animation::Tween::` возвращают chainable
`TweenHandle`. `TweenManager` (singleton) тикается из `Application::Frame`
до `Scene::Update` - tweened-значения актуальны в пользовательском
OnUpdate.

```cpp
using namespace Fire2D::Animation;

// Простой move:
Tween::Move(*gameObject, { 5.0f, 0.0f }, 1.0f).SetEase(Easing::OutQuad);

// Chained options:
Tween::Color(*image, { 1, 0, 0, 1 }, 0.3f)
    .SetEase(Easing::InOutCubic)
    .SetDelay(0.1f)
    .SetLoops(-1, TweenLoopType::Yoyo)   // -1 = infinite; Yoyo инвертирует direction
    .OnComplete([]{ /* fires на Once или каждый цикл если onCompleteEveryLoop */ })
    .OnUpdate([](float t) { /* t = eased value 0..1 */ });

// Сохранить handle для Pause/Resume/Kill:
auto h = Tween::Fade(*image, 0.0f, 0.5f);
h.Pause();
h.Resume();
h.Kill();    // прерывает + onKill callback. onComplete НЕ fires.

// Generic float tween (caller отвечает за lifetime ссылочной переменной):
float myProgress = 0.0f;
Tween::ValueTo(myProgress, 1.0f, 2.0f);
```

**Factories (Fire2D/Animation/Tween.h):**

World / general:
- `Move(GameObject&, Vec2 target, dur)` - `transform.SetPosition`
- `Scale(GameObject&, Vec2 target, dur)` - `transform.localScale`
- `Rotate(GameObject&, float rad, dur)` - `transform.SetRotation`
- `Color(Image&, Color, dur)` / `Fade(Image&, alpha, dur)`
- `ColorSR(SpriteRenderer&, ...)` / `FadeSR(SpriteRenderer&, ...)`
- `ValueTo(float& value, target, dur)`

UI (RectTransform):
- `RectMove(RectTransform&, Vec2 anchored, dur)` - `anchoredPosition`
- `RectScale(RectTransform&, Vec2 target, dur)` - `localScale`. GetRect()
  применяет scale вокруг pivot point - визуально элемент растёт/уменьшается
  на месте, оставаясь приколочен анкорами. Подходит для pulse/bounce/hover
  эффектов на любом UI-элементе.
- `RectSize(RectTransform&, Vec2 sizeDelta, dur)` - меняет `sizeDelta`
  (логический размер до scale'а). Тоже валидный путь, но RectScale обычно
  читабельнее и не ломает layout-математику родителя.

Audio:
- `Volume(AudioHandle, target, dur)` - громкость конкретного звука (handle от
  `Audio::Play/PlayOneShot/PlayClipAtPoint`). Доигравший голос → apply no-op.
  Идиомы: fade-in BGM, ducking под диалог, crossfade двух треков (см. Tween.h).
- `Volume(shared_ptr<AudioVoice>, target, dur)` - то же для своих голосов
  (SoundFont, AudioStream); держит weak_ptr.
- `Pitch(AudioHandle, target, dur)` - высота/скорость звука (разгон мотора).
- `MasterVolume(target, dur)` - global через `Audio::Current()->SetMasterVolume`.
  Pause-menu fade-to-silence / game-over.

**Easing:** Linear, In/Out/InOut Quad/Cubic/Sine/Expo, OutBack, OutElastic,
OutBounce. Закрытые формы (easings.net стандарт).

**`Animation::CubicBezier`** - кривая по двум контрольным точкам (CSS
`cubic-bezier`, интерполяция ключей MMD / After Effects): `{ x1, y1, x2, y2 }`,
`Evaluate(t)` - y при x = t (Ньютон + деление пополам), `IsLinear()`.

**`Animation::HumanBodyBones`** - роли костей гуманоида в порядке Unity
(Hips ... UpperChest, `Count`) + `HumanBodyBoneName(b)` / `HumanBodyBoneFromName(s)`
с именами как в humanDescription Unity (`"Left Thumb Proximal"`): общий язык для
переноса анимации между скелетами с разными именами костей.

**Lifetime:** factories с GameObject/Component автоматически устанавливают
owner (флаг жизни объекта, см. WeakRef). Owner уничтожен → tween auto-killed
с onKill callback'ом в начале следующего Tick'а - и когда память уже освобождена
(раньше tween читал `owner->IsAlive()` у освобождённого объекта). Sequence
убивается целиком, когда уничтожен объект любого её tween'а (как DOTween):
дочерние tween'ы пишут в цель голой ссылкой. При смене сцены
`TweenManager::KillAll()` вызывается автоматически Application'ом.

**LoopType:**
- `Restart` - elapsed обнуляется, начинается с frame 0
- `Yoyo` - direction инвертируется (forward → backward → forward)

#### Sequence (composite tween - parallel/sequential)

```cpp
Sequence()
    .Append(Tween::RectSize(*rt, { 170, 170 }, 0.5f).SetEase(Easing::OutBack))
    .Insert(0.0f, Tween::Color(*img, red, 0.5f))           // parallel со scale
    .AppendInterval(0.3f)                                   // pause
    .Append(Tween::RectSize(*rt, { 120, 120 }, 0.5f))       // back to original
    .Insert(0.8f, Tween::Color(*img, white, 0.5f))          // parallel
    .AppendInterval(0.5f)
    .SetLoops(-1, TweenLoopType::Restart)
    .OnComplete([]{ ... });
```

- `Append(handle)` - child stage за концом предыдущего step'а
- `AppendInterval(s)` - пустая пауза
- `AppendCallback(cb)` - inline-callback в timeline'е
- `Insert(time, handle)` - child запускается в abs `time` от начала
  (используется для parallel - несколько Insert на одинаковое время)
- `InsertCallback(time, cb)`
- Chained config: `SetDelay`, `SetLoops`, `OnComplete`, `OnKill`
- State: `Pause/Resume/Kill/IsActive`

Sequence детачит child из TweenManager и тикает сам по timeline'у.
SequenceImpl хранит `std::vector<SequenceStep>`; внутри Tick'а
проматывает каждый step с computed `seqTime - step.startTime`.

**Yoyo loop для Sequence в v1 не support'ится** - children apply lambdas
не reverse-aware. Используй Restart для обоих.

#### Lazy start-capture

Tween factories снимают `start` value **лениво** - при первом `apply(t)`
вызове, а не при создании TweenImpl. Это критично для Sequence: все child
tweens создаются ДО Play sequence'а, и eager-capture дал бы snapshot ДО
первого stage'а; second-stage "back to original" получил бы `start == target ==
исходное` → instant-snap без анимации.

Реализация: `LazyStart<T>` (Animation/LazyStart.h) - `shared_ptr` обёртка
с `{value, captured=false}`, capture'нная в apply lambda. На первый apply
снимается текущее значение target'а. `TweenImpl::resetLazy` - callback,
который Sequence вызывает в `ResetSteps` на loop restart, чтобы каждая
итерация снова сняла актуальное current-значение. Standalone tween loops
resetLazy НЕ вызывают (поведение идентично eager-capture: start фиксирован
после первого apply'а).

---

## Math

```cpp
// Константы (Fire2D::)
Pi, Tau, HalfPi, Deg2Rad, Rad2Deg

// Утилиты (Fire2D::)
Clamp, Min, Max, Lerp, Saturate, SmoothStep, Radians, Degrees
```

### Mathf:: (Unity-style)

```cpp
Mathf::Sin/Cos/Tan/Asin/Acos/Atan/Atan2
Mathf::Sqrt, Pow, Exp, Log, Log2, Log10
Mathf::Abs, Sign, Approximately(a, b)
Mathf::Floor/Ceil/Round (+ ToInt-варианты)
Mathf::Clamp, Clamp01, Lerp, LerpUnclamped, InverseLerp
Mathf::Repeat(t, length), PingPong(t, length)
Mathf::DeltaAngle(a, b), LerpAngle(a, b, t)
Mathf::MoveTowards(cur, tgt, maxDelta)
Mathf::MoveTowardsAngle(cur, tgt, maxDelta)
Mathf::SmoothDamp(cur, tgt, vel, smoothTime, dt)    // критически-задемпфированная пружина
Mathf::SmoothDampAngle(...)
```

### Vec2 (Unity-style Vector2)

```cpp
// Instance (Unity-properties)
v.Magnitude()     v.SqrMagnitude()     v.Normalized()     v.Normalize()     v.Set(x, y)

// Static (Unity Vector2.Distance и т.п.)
Vec2::Distance(a, b)         Vec2::SqrDistance(a, b)
Vec2::Dot(a, b)              Vec2::Cross(a, b)
Vec2::Scale(a, b)            Vec2::Min(a, b)     Vec2::Max(a, b)
Vec2::Lerp(a, b, t)          Vec2::LerpUnclamped(a, b, t)
Vec2::MoveTowards(cur, tgt, maxDelta)
Vec2::Reflect(inDir, normal)
Vec2::ClampMagnitude(v, maxLen)
Vec2::Angle(from, to)        // unsigned [0, Pi]
Vec2::SignedAngle(from, to)  // signed [-Pi, Pi], Y-up
Vec2::SmoothDamp(cur, tgt, vel, smoothTime, dt)
Vec2::Perpendicular(v)

// Константы
Vec2::Zero()  Vec2::One()  Vec2::Up()  Vec2::Down()  Vec2::Left()  Vec2::Right()
```

`using Vector2 = Vec2;` - можно писать любой.

### Другие типы

- `Vec3/4`, `Mat3/4`, `Quat` (`AngleAxis`, `Euler`, `LookRotation`, `FromToRotation`, `Slerp`);
  `Math::Dot/Cross/Length/Normalize/ProjectOnPlane` (Vec3)
- `Transform2D` - структура (position/rotation/scale). Используется низкоуровневыми API; `GameObject` использует обёртку `Transform` с иерархией.
- `Rect` - (x, y, width, height), Y-вверх. `.Left()/.Right()/.Bottom()/.Top()/.Center()/.Size()/.Contains/.Intersects`
- `Bounds` (Unity Bounds) - 3D AABB: центр + `extents`, `FromMinMax`, `Encapsulate`, `Contains`, `Intersects`, `Transformed(Mat4)`
- `Plane` - `Dot(normal, p) + distance`, `SignedDistance`, `Normalized`, `FromPointNormal`
- `Frustum` - 6 плоскостей внутрь из ViewProjection (`FromMatrix(vp, clipDepthZeroToOne)` -
  конвенция глубины та же, что у проекции), `Contains(p)`, `Intersects(Bounds)`

---

## Color

`Fire2D::Color` (top-level namespace) - линейный RGBA [0..1]. Один тип на весь
движок: UI/SpriteRenderer/Text/Selectable/vertex types/debug draw/Material
все используют `Color`. Бинарно совместим с `Math::Vec4` (4 float'а r/g/b/a),
есть implicit `operator Vec4()` для vertex buffer'ов и `Material::SetVec4`.

```cpp
// Поля
Color c{ 1.0f, 0.0f, 0.5f, 1.0f };
c.r c.g c.b c.a                              // именованный доступ

// Named константы
Color::White()    Color::Black()   Color::Red()    Color::Green()
Color::Blue()     Color::Yellow()  Color::Cyan()   Color::Magenta()
Color::Gray()     Color::Transparent()

// Hex (Unity/CSS-style)
auto x = Color::Hex(0x80C0FFFF);             // 0xRRGGBBAA
auto y = Color::Hex(0x80C0FF, 0.5f);         // 0xRRGGBB + alpha

// Утилиты
img->color = orig.WithAlpha(0.5f);           // тот же rgb, новая alpha
auto m = Color::Lerp(red, blue, 0.5f);       // компонентный lerp

// Material:
mat->SetColor("u_Tint", Color::White());     // под капотом → SetVec4

// Tween:
Tween::Color(*image, Color::Red(), 0.3f);
Tween::Fade(*image, 0.0f, 0.5f);             // только альфа
```

Файл: [fire2dengine/include/Fire2D/Graphics/Color.h](fire2dengine/include/Fire2D/Graphics/Color.h).

### HDRColor - цвет ярче 1 (Unity HDR Color Picker)

```cpp
HDRColor glow(Color::Hex(0x66CCFF), 2.0f);   // базовый цвет (sRGB 0..1) + интенсивность в СТОПАХ
glow.Scale();        // 2^intensity = 4
glow.ToRender();     // в шейдер: ToRender(color) * 2^intensity (альфа без множителя)
glow.Value();        // author: color * 2^intensity
HDRColor::FromLinear(Color{ 6, 3, 0.75f, 1 });   // -> intensity = log2(6), color - в sRGB
mat->SetColor("_EmissionColor", glow);           // перегрузка Material::SetColor
```
Множитель 2^intensity уже линейный - не проходит sRGB-кривую (эмиссия Poiyomi
`цвет * strength` = `HDRColor(цвет, log2(strength))`). Используют: эмиссия, `Bloom::tint`,
`ColorAdjustments::colorFilter` (override'ы объёмов). Файл: `Graphics/HDRColor.h`.

---

## Input

```cpp
using namespace Fire2D::Input;

IsKeyDown(Key::W)         // удерживается
IsKeyPressed(Key::Space)  // нажата в этом кадре
IsKeyReleased(Key::Escape)

IsMouseDown(MouseButton::Left)
IsMousePressed(MouseButton::Left)    // "щелчок" - только кадр нажатия
IsMouseReleased(MouseButton::Left)
Vec2  pos   = MousePosition();       // пиксели, Y вниз
Vec2  delta = MouseDelta();
float wheel = MouseWheel();
```

**Конверсия в мир:** `auto worldPos = Graphics::MainCamera()->ScreenToWorld(Input::MousePosition());`

### Touch и Unity-style mouse compatibility

```cpp
int count = Input::TouchCount();
for (int i = 0; i < count; ++i) {
    const Touch& t = Input::GetTouch(i);
    // t.id, t.position, t.deltaPosition, t.phase
}
const Touch* t = Input::FindTouch(fingerId);   // nullptr если уже нет
```

`TouchPhase`: `Began`, `Moved`, `Stationary`, `Ended`, `Canceled`. Завершённые касания
остаются доступны до конца текущего кадра, включая быстрый tap с Began+Ended в одном
poll'е. `deltaPosition` обнуляется между кадрами.

Primary touch (первый палец) эмулирует `MousePosition`, `MouseDelta` и левый
`MouseButton`. Он закреплён до Ended/Canceled: второй палец не перехватывает курсор,
а новый primary не назначается посреди жеста остальным пальцам. Поэтому `EventSystem`,
`Button`, `Slider`, `Scrollbar` и `TextInput` работают через существующий mouse API без
touch-специфичного кода. Backend отправляет `Input::detail::OnTouch`; mouse-синтез живёт
в общем `Input`, а не в Android backend.

### Геймпады - модель устройства, общий API, свои драйверы

Один API на все геймпады и платформы: игра не ветвится по модели/ОС. Кнопки -
**по позиции** (`South/East/West/North` - нижняя/правая/левая/верхняя кнопка
ромба, как SDL3 / Unity buttonSouth), подписи - по модели. Возможности, которых
у устройства нет, - тихий no-op (`Has(GamepadFeature)` - проверить заранее).

```cpp
Gamepad* pad = Input::PrimaryGamepad();     // последний активный; НИКОГДА не nullptr
Gamepad* p2  = Input::GetGamepad(1);        // слот 0..kMaxGamepads-1 (8); пустой - IsConnected()==false
if (!pad->IsConnected()) { /* нет геймпада */ }

// Устройство
pad->Family();   // GamepadFamily::PlayStation | Xbox | Nintendo | Unknown
pad->Model();    // GamepadModel::DualSense | DualSenseEdge | DualShock4 | XboxSeries | SwitchPro | JoyConLeft ...
pad->Name();     // "DualSense Wireless Controller"
pad->Info();     // + connection (Usb/Bluetooth/Wireless/Virtual), backend (Hid/XInput/Generic/Virtual), VID/PID, features
pad->Has(GamepadFeature::Gyro);

// Кнопки (защёлки: нажатие+отпускание между кадрами не теряется)
pad->IsDown(GamepadButton::South);  pad->IsPressed(...);  pad->IsReleased(...);
pad->AnyPressed();                  // первая нажатая в кадре (Count - нет): "Press any button", ребинд
pad->IsPressed(pad->ConfirmButton());   // South, у Nintendo - East (A справа); CancelButton()
// LeftTrigger / RightTrigger - тоже кнопки (ось >= pad->triggerPressPoint, 0.5)

// Оси (deadzone применён; Y вверх)
Vec2  move = pad->LeftStick();      // радиальная deadzone [stickDeadzoneMin 0.125, stickDeadzoneMax 0.925] -> [0,1]
float gas  = pad->RightTrigger();   // [0,1]
pad->DPad();                        // крестовина вектором
pad->RawLeftStick(); pad->RawAxis(GamepadAxis::LeftX);   // как отдаёт устройство

// Сенсоры / тачпад / батарея
pad->Gyro();            // рад/с: X вправо, Y вверх, Z к игроку
pad->GyroDelta();       // рад за кадр (интеграл по всем репортам - прицеливание без дрожи от fps)
pad->Accelerometer();   // g
pad->Touch(0);          // { down, id, position [0,1] от левого верхнего угла }
pad->Battery();         // { state Wired/Discharging/Charging/Full/Unknown, level [0,1] или -1 }

// Вывод
pad->SetRumble(low, high, /*duration*/ 0.3f);  // моторы [0,1]; duration>0 - выключится сам
pad->SetLightColor(Color::Red());               // лайтбар DualSense/DS4
pad->SetPlayerIndex(1);                         // рисунок индикатора игрока как у консоли (-1 погасить)
pad->SetPlayerLeds(0x15);                       // сырые биты

// Подписи для подсказок
pad->Label(GamepadButton::South);       // ButtonLabel::Cross / A / B (Nintendo)
pad->ButtonName(GamepadButton::Back);   // "Create" (DS5) / "Share" (DS4) / "View" / "-" ...

// Возможности модели
if (auto* ds = pad->DualSense()) {      // nullptr - не DualSense на HID-драйвере
    ds->SetRightTriggerEffect(TriggerEffect::Weapon(3, 6, 8));   // зоны 0..9, сила 1..8
    ds->SetLeftTriggerEffect(TriggerEffect::Feedback(2, 5));     // + Vibration(start, ampl, Hz), Raw(11 байт), Off()
    ds->SetMicLed(MicLed::Pulse);
}

// Подключения (начало кадра, до OnUpdate); + pad->WasConnectedThisFrame()
int id = Input::AddGamepadConnectionListener([](Gamepad& p, bool connected) { ... });
Input::RemoveGamepadConnectionListener(id);
```

- **Слот - постоянный объект**: указатель можно хранить; тот же геймпад после
  переподключения возвращается в СВОЙ слот (личность: MAC DualSense, слот XInput,
  GUID GLFW). При подключении слот ставит индикатор игрока и цвет лайтбара по номеру.
  **Выход из игры** (`~Application` -> `ShutdownGamepads`): вывод возвращается к тому же
  виду подключения - вибрация 0, триггеры свободны, Mute погашен, лайтбар и индикатор по
  номеру слота (раньше лайтбар/индикатор оставались цветом игры до выключения геймпада);
  последний репорт поток HID шлёт принудительно. Убитый процесс (без деструкторов) -
  не сбрасывается.
- **Бэкенды** (порядок = приоритет, дубликаты по VID/PID отсекаются):
  1. **HID - свои драйверы** (без SDL): полный доступ к железу. Сейчас -
     **DualSense / DualSense Edge** (USB + Bluetooth: кнопки, стики, триггеры,
     тачпад, гироскоп/акселерометр с калибровкой, батарея; вибрация, лайтбар,
     индикатор игрока, светодиод Mute, адаптивные триггеры; BT CRC). Поток на
     устройство читает на частоте контроллера, вывод пишет при изменении.
  2. **XInput** (Windows, грузится динамически): Xbox и XInput-совместимые
     (+ Guide, VID/PID -> модель, вибрация, батарея).
  3. **Generic - GLFW** (маппинги базы SDL): всё остальное, только кнопки и оси;
     семейство/модель по VID/PID из GUID (в браузере - из имени).
- **Транспорт HID** - `src/Input/Hid/` (Windows: SetupAPI + hid.dll + overlapped
  I/O + `CM_Register_Notification` для hot-plug). Протокол - чистые функции
  (`Input/Drivers/DualSenseProtocol.h`), тестируются headless. Linux hidraw /
  macOS IOKit / Switch (libnx) - следующие этапы; там пока GLFW.
- **База моделей** - `Input/GamepadDb.h`: VID/PID -> модель, подписи, рисунки
  индикатора, разбор GUID GLFW.
- **Свой геймпад в слот**: `Input::ConnectVirtualGamepad(std::shared_ptr<IGamepadDevice>)`
  (тесты, повтор записи, сетевой игрок, экранный джойстик). Отключение - `IsAlive()=false`.
- **Отладка протокола**: `pad->LastRawReport(bytes)` (последний входной репорт HID),
  `pad->Stats()` (частота репортов, отброшенные по CRC).
- HARD BREAK (2026-11): старые `IsGamepadConnected/IsGamepadButtonDown/GetLeftStick/
  GetGamepadAxis`, кнопки `A/B/X/Y/LB/RB`, алиасы `DualSense::`/`N3DS::` удалены.
- Демо: `demos/InputDemo` (все поля устройства, схема кнопок с подписями модели,
  стики/deadzone, тачпад, гироскоп, hex сырого репорта; клавиши 1-8 - вывод, R -
  запись репортов, V - виртуальный геймпад с клавиатуры).

### Действия (Input Actions) - привязки, схемы, переназначение, подсказки

Игра спрашивает **действия**, а не клавиши: одно действие привязано к
клавиатуре, мыши и любому геймпаду сразу (Unity Input System, code-first).

```cpp
struct GameActions {                          // член сцены / объекта
    InputActionMap map{ "Gameplay" };         // движок обновляет живые наборы сам
    InputAction& move  = map.AddVector2("Move")
                            .BindVector(Key::W, Key::S, Key::A, Key::D)   // составная: вверх, вниз, влево, вправо
                            .Bind(GamepadControl::LeftStick);
    InputAction& jump  = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& turn  = map.AddAxis("Turn").BindAxis(Key::Q, Key::E).Bind(GamepadAxis::RightX);
    InputAction& ok    = map.AddButton("Ok").Bind(Key::Enter).Bind(GamepadControl::Confirm);  // East у Nintendo
};

velocity = actions.move.Vector() * speed;     // длина <= 1 (диагональ WASD нормирована)
if (actions.jump.IsPressed()) Jump();         // + IsDown / IsReleased / Value / HeldTime
if (Gamepad* pad = actions.jump.LastGamepad()) pad->SetRumble(0.3f, 0.6f, 0.1f);   // тот, кем нажали
```

- **Контролы** (`InputControl`, неявно из перечислений): `Key`, `MouseButton`,
  `MouseControl::Delta/Scroll`, `GamepadButton`, `GamepadAxis`,
  `GamepadControl::LeftStick/RightStick/DPad/Confirm/Cancel`. Привязки: `Bind(c, scale)`
  (scale -1 - инверсия, чувствительность), `BindAxis(neg, pos)`, `BindVector(up, down, left, right)`.
  Ось в КНОПКЕ - направленная: нажата, когда значение ПОСЛЕ scale >= `pressPoint`
  (`AddButton("Down").Bind(GamepadAxis::LeftY, -1)` - стик вниз, стик вверх не нажимает;
  колесо в кнопке - только в свою сторону). Осевое действие на той же оси - `IsDown` в обе
  стороны (по |value|).
- **Объединение**: кнопка нажата, если нажата любая привязка; ось/вектор - привязка с
  наибольшей величиной (клавиша сильнее слегка наклонённого стика). Защёлки: тап между
  кадрами даёт IsPressed+IsReleased. Вторая привязка, нажатая при уже зажатой первой, - не
  новое нажатие. `pressPoint` (0.5) - порог аналога для IsDown.
- **Набор** (`InputActionMap`): `Enable/Disable` (выключенный - нейтральные значения; включение
  при зажатой кнопке не даёт IsPressed), устройства `useKeyboardMouse` + `gamepadSlot`
  (`kAnyGamepad` / `kNoGamepad` / слот - локальный мультиплеер: у игрока свой набор).
  `CurrentScheme()` (KeyboardMouse / Gamepad - по последнему вводу, при отключении геймпада -
  назад к клавиатуре), `CurrentGamepad()`.
- **Подсказки**: `action.DisplayName()` по текущей схеме ("Space" <-> "Cross" / "A" / "B";
  составные "W/A/S/D"), `BindingFor(scheme)`. `InputPrompts.h`: `ControlDisplayName(c, pad)`,
  `KeyName(key)`, `ControlIconId(c, family, model)` - стабильные id для спрайтов иконок:
  `keyboard/space`, `mouse/left`, `playstation/cross`, `xbox/a`, `nintendo/minus`, `xbox/dpad_up`,
  `playstation/left_stick` (Unknown-семейство - набор xbox).
- **Переназначение** (`InputRebind`): ждёт первое НОВОЕ нажатие устройства схемы этой привязки
  (клавиатурной - клавиатура и мышь, геймпадной - геймпады набора) и подходящего контрола
  (кнопки - для кнопочных и частей составных; оси/стики/крестовина - для одиночных осей и
  векторов). `cancelKey` (Escape). Пока ждёт и в кадре поимки **все наборы молчат** (нажатие не
  срабатывает как действие; удержанная потом кнопка не даёт IsPressed). Колбэк может удалить
  своё переназначение.
```cpp
m_Rebind = std::make_unique<InputRebind>(jump, jump.BindingIndex(InputScheme::Gamepad));
m_Rebind->onComplete = [this](InputControl c) { std::ofstream(path) << map.SaveOverrides(); };
```
- **Сохранение**: `SaveOverrides()` - строки `Action/binding[/part]=Control` только отличий от
  кода (`Jump/0=Keyboard/J`, `Move/0/left=Keyboard/Left`); `LoadOverrides(text)` (кривые строки
  пропускает, возвращает число применённых), `ResetOverrides()`. Текст контрола:
  `Keyboard/Space`, `Mouse/Left`, `Gamepad/South`, `Gamepad/LeftStick` (стик), `Gamepad/LeftStickPress`
  (нажатие стика), `GamepadAxis/LeftTrigger`. Привязки адресуются индексом - меняешь порядок
  привязок в коде, старые сохранения применятся не туда.
- Кадр: `detail::UpdateGamepads` -> `detail::UpdateActions` (переназначения, потом наборы) -> OnUpdate.
- Демо: `demos/ActionsDemo` (подсказки переключаются с устройством, пауза с навигацией меню,
  экран переназначения с сохранением в persistentDataPath/controls.cfg).

---

## Graphics - низкоуровневое

### Texture

```cpp
auto tex = Assets::LoadTexture("fres://Sprites/Player");   // через кэш (запечённая или картинка)
auto tex = Graphics::Texture::Create(data, opts);          // из IO::TextureData (см. "Текстура: данные ассета")
auto tex = Graphics::Texture::FromPixels(pixels, w, h, RHI::PixelFormat::RGBA8, opts);
auto tex = Graphics::Texture::White();

Graphics::TextureOptions opts;
opts.minFilter = RHI::TextureFilter::Nearest;       // или Linear
```

### Direct3D 12 + DXIL

Бэкенд `src/RHI/D3D12/` (d3d12.dll / dxgi.dll грузятся в рантайме - exe стартует и
без D3D12). Немедленная модель RHI (как GL) поверх D3D12:
- **Список команд всегда открыт**, загрузки ресурсов пишутся в него в порядке
  вызовов; `Present` (`IRenderDevice::OwnsSwapchain() == true` - Application зовёт
  его вместо `IGraphicsOutput::SwapBuffers`) закрывает кадр, 2 кадра в полёте (fence),
  swapchain flip-discard x3 RGBA8 + D24S8 (как FBO 0), ресайз по клиентской
  области окна, tearing при vsync off.
- **Буферы**: Uniform и Dynamic/Stream - копия на CPU + срез кольца загрузки на
  отрисовку (как `glBufferSubData` между draw'ами); Static - видеопамять, Update
  копированием в списке команд.
- **Привязки**: корневая сигнатура b0..b3 (корневые CBV) + таблицы t0..t15 / s0..s15
  (пустые слоты - null SRV / сэмплер 0). Таблица SRV кадра общая для одинакового набора
  текстур (ключ - ресурсы и их SRV): сотни отрисовок домов/каскадов теней - одна таблица,
  кольцо дескрипторов (4096 таблиц на кадр) не кончается. Юнит текстуры = регистр (`.fgs` хранит
  юнит = индекс Texture2D-property, с нуля). `SetUniform1i` - no-op.
- **PSO** кэшируются на конвейер по эффективному состоянию (база +
  SetBlend/Depth/StencilState) и форматам таргета; input layout - семантики из
  входной сигнатуры DXIL (ISG1) по location'ам `.fgs`.
- Ресурсы освобождаются отложенно (могут быть в невыполненном списке); после
  уничтожения устройства деструкторы ресурсов просто отпускают COM-объекты.
- `Origin() = TopLeft`, `ClipSpaceDepthZeroToOne() = true`; `Viewport` и readback
  RHI - от левого нижнего угла (бэкенд пересчитывает); readback отдаёт строки
  сверху вниз (`IsYFlipped() == false`).
- Нет пока: `BlitColor` с масштабом (копия только 1:1 / резолв MSAA), MSAA-глубина
  как текстура (как в GL).

**DXIL**: Fire2DShaderc компилирует каждый вариант ещё и через DXC (SM 6.0, HLSL
2021, `FIRE2D_UV_STARTS_AT_TOP=1`) - цель `ShaderBinaryTarget::DXIL`, `.fgs` v13.
Ошибка DXC = ошибка сборки. DXC вшит: `tools/Fire2DShaderc/external/dxc`
(`dxcompiler.dll` v1.9, MIT/LLVM; `dxil.dll` не нужен - DXC 1.9 подписывает сам),
копируется рядом с Fire2DShaderc.exe; без него (не Windows) цели DXIL просто нет.

**HARD BREAK (2026-11)**: `IRenderDevice::Initialize(ProcLoaderFn)` →
`Initialize(const DeviceInitInfo&)` (`glProcLoader` / `nativeWindow` HWND / размер /
`debugLayer`); `RHI::CreateDevice()` → `CreateDevice(GraphicsAPI)`; `Window(desc,
WindowSurface::OpenGLES | None)` + `NativeWindowHandle()` / `HasGLContext()`.

**Проверка**: `FIRE2D_RHI=d3d12 FIRE2D_D3D12_DEBUG=1 RenderTests.exe` - 238/238, как
на GL; все демо идентичны GL и без сообщений debug layer.

### Возможности устройства - `IsFeatureSupported(DeviceFeature)`

Один запрос на все да/нет-возможности бэкенда (по живому устройству и драйверу):
```cpp
if (device.IsFeatureSupported(RHI::DeviceFeature::RayTracing)) { /* DXR */ }
if (Graphics::IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) { /* RGBA16F RT */ }  // текущее устройство
RHI::DeviceFeatureName(f);   // "RayTracing" - для логов
```
| `DeviceFeature` | Что | GLES3 | D3D12 |
|---|---|---|---|
| `Instancing` | `DrawIndexedInstanced` | да | да |
| `MultisampleRenderTargets` | `sampleCount > 1` | да | да |
| `DepthTexture` | `depthAsTexture` | да | да |
| `SharedDepthStencil` | `CreateRenderTargetSharingDepthStencil` (маска post-fx) | да | да |
| `ColorRenderableFloat` | рисование в RGBA16F/32F | probe (EXT_color_buffer_float) | да |
| `SrgbBackbuffer` | backbuffer сам кодирует linear->sRGB | нет | нет |
| `AnisotropicFiltering` | `MaxAnisotropy() > 1` | расширение | да |
| `RandomWriteTextures` | `randomWrite` (RWTexture2D) | нет | да |
| `StorageBuffers` | `BufferUsage::Storage` | нет | да |
| `RayTracing` / `RayQuery` | DXR 1.0 / 1.1 | нет | по видеокарте |
| `AccuratePresentTime` | `GetTime()` по развёртке дисплея | Windows (DWM) | нет |
| `GpuTimestamps` | `BeginGpuTimer` / `ReadGpuTimings` (профайлер кадра) | `EXT_disjoint_timer_query` | да |

- Метод чистый виртуальный: новый бэкенд обязан ответить на каждую возможность.
- Лимиты (`MaxTextureSize`, `MaxAnisotropy`), запросы с параметром
  (`SupportsTextureFormat`, `SupportsShaderFormat`) и соглашения бэкенда (`Origin`,
  `ClipSpaceDepthZeroToOne`, `OwnsSwapchain`) - отдельные методы.
- Лог при старте: `Render features: Instancing, ..., RayTracing, RayQuery`.
- Гарантия - RenderTests `DeviceFeatures`: заявленное создаётся и работает, у
  трассировки объекты создаются ровно тогда, когда она заявлена.
- **HARD BREAK (2026-11)**: `SupportsColorRenderableFloat()` / `BackbufferIsSrgbEncoded()`
  / `HasAccuratePresentTime()` / `RayTracingSupport()` + `RayTracingTier` удалены ->
  `IsFeatureSupported(DeviceFeature::ColorRenderableFloat / SrgbBackbuffer /
  AccuratePresentTime / RayTracing / RayQuery)`; `Graphics::SupportsRayTracing()` ->
  `Graphics::IsFeatureSupported(RHI::DeviceFeature::RayTracing)`.

### Shader + Material

Шейдеры авторятся **только** как `.shader` (HLSL) и пекутся Fire2DShaderc'ом
в мульти-таргет `.fgs` blob (см. [docs/Shaders.md](docs/Shaders.md)). Никакого
inline-GLSL в C++ (`Shader::FromSource` удалён) - и движковые built-in'ы
(Sprite/Line/SDF_Text), и пользовательские шейдеры идут одним путём.

**Precision-типы (Unity-style):** `float*`/`half*` - нативные HLSL; `fixed*`
авто-алиасится на `half` в HlslInjector (Unity CG-тип, в стандартном HLSL его
нет) - порт Unity-шейдеров компилится. Точность на GLES3 ставит SPIRV-Cross
(mediump default + highp на критичном), не тип автора - как Unity (desktop=float,
mobile/web=relaxed; аппаратного 16-бит/lowp это не даёт). Детали - docs/Shaders.md.

```cmake
# CMake: встроить blob в .exe (MODE EMBED по умолчанию) → kShader_MyShader[]
fire2d_add_shader(TARGET MyDemo SHADER MyShader.shader)
```

```cpp
// EMBED-путь: встроенный .fgs-массив -> данные шейдера -> шейдер.
#include <Fire2D/IO/Shader/ShaderSerialization.h>
namespace Fire2D::Shading {
    extern const std::uint8_t kShader_MyShader[];
    extern const std::size_t  kShader_MyShader_Size;
}
IO::ShaderData data;
auto shader = IO::ReadShaderData(Shading::kShader_MyShader, Shading::kShader_MyShader_Size, data)
                  ? Graphics::Shader::Create(data) : nullptr;    // layout из reflection

// Или с диска / через кэш (MODE EXTERNAL → MyShader.fgs):
auto shader2 = Assets::LoadShader("fres://MyShader");

auto mat = std::make_shared<Graphics::Material>(shader);
mat->SetColor  ("_Tint",    Color::White());   // property из properties{}-блока
mat->SetTexture("_MainTex", texture, 0);
// Built-ins (u_ViewProj, u_Time, ...) движок ставит сам через EngineConstants UBO.
mat->Apply();  // биндит pipeline + MaterialConstants UBO
```

**Данные шейдера (`IO::ShaderData`)** - как у остальных ассетов: `Graphics::Shader` о файлах
не знает. Fire2DShaderc компилирует `.shader` в данные (`BuildShaderData`) и пишет их общей
записью; движок читает той же парой.
```cpp
IO::ShaderData data;   // name, properties (IO::ShaderProperty), subShaders (теги в порядке файла,
                       // pass'ы: state, materialFields, samplers, vertexLayout, keywords, variants
                       // с blob'ами под цели ShaderBinaryTarget), fallback, sourcePath + hotReloadDeps
IO::ReadShaderData(bytes.data(), bytes.size(), data, &error);
std::vector<uint8_t> file = IO::WriteShaderData(data);
auto shader = Graphics::Shader::Create(data, overrideLayout);   // + ReloadPipelines(data)
// Трассировка: IO::RayTracingShaderData + Read/WriteRayTracingShaderData, RayTracingShader::Create(data)
```
- `ShaderRenderState` (pass.state) - фиксированные стадии как записаны автором: не заданные
  `zwrite` / `ztest` пустые (`std::optional`), `ToRenderState()` даёт `RHI::RenderState` с
  умолчаниями устройства.
- Файлы (`IO/Shader/`): `ShaderData.h`, `SubShader.h`, `ShaderPass.h`, `ShaderRenderState.h`,
  `ShaderProperty.h`, `ShaderTextureOptions.h`, `ShaderUboField.h`, `ShaderSamplerBinding.h`,
  `ShaderVariant.h`, `ShaderProgramBlobs.h`, `ShaderBinaryTarget.h`, `ShaderSerialization.h`
  (+ `src/IO/Shader/ShaderSerialization.cpp` - собирается и в движок, и в Fire2DShaderc),
  `Layout/` (коды стадий и форматов вершин в файле); трассировка - `RayTracingShaderData.h`,
  `RayTracingBinding.h`, `RayTracingConstant.h`, `RayTracingHitGroup.h`,
  `RayTracingShaderSerialization.h`.
- Чтение строгое: неизвестный код стадии / формата / типа свойства, обрезанный файл, другая
  версия - ошибка с причиной (раньше неизвестный код молча становился значением по умолчанию).
- **HARD BREAK (2026-11)**: `Shader::FromBinary / FromFile / FromMemory`, `Shading::ParseShaderBinary`
  / `LoadShaderBinaryFile`, `RayTracingShader::FromMemory / FromFile`, `Shading::SerializeRayTracingShader`
  / `ParseRayTracingShader` удалены -> `IO::ReadShaderData` + `Shader::Create(data)`,
  `IO::ReadRayTracingShaderData` + `RayTracingShader::Create(data)` (по пути - `Assets::LoadShader` /
  `LoadRayTracingShader`). Типы `Shading::ShaderAsset` / `ShaderPass` / `ShaderProperty` / `UboField` /
  `SamplerBinding` / `CompiledBlobs` / `RayTracingShaderAsset` -> `IO::ShaderData` / `ShaderPass` /
  `ShaderProperty` / `ShaderUboField` / `ShaderSamplerBinding` / `ShaderProgramBlobs` /
  `RayTracingShaderData`; `Shading::SerializedPropertyType` / `SerializedUboFieldType` /
  `SerializedTextureFilter/Wrap` / `TextureLoadOptions` -> `IO::ShaderProperty::Type` /
  `ShaderUboField::Type` / `ShaderTextureOptions::Filter/Wrap`; `RayTracingBindingKind` /
  `RayTracingConstantBaseType` -> `IO::RayTracingBinding::Kind` / `RayTracingConstant::BaseType`;
  `Shading/ShaderBinary.h` (`kShaderBinaryVersion`, `ShaderBinaryTarget`) -> `IO/Shader/`. В
  `Shading::` остались только встроенные массивы `kShader_*` / `kRayTracingShader_*`. Запечённые
  шейдеры байт в байт прежние, `.fgs` v13 и `.frt` v1 не менялись.

**Built-in шейдеры движка** - готовые гетеры (кэшированы, нужен активный device),
не надо вручную таскать `kShader_*`:

```cpp
using namespace Fire2D::Graphics;
auto mat = std::make_shared<Material>(BuiltinShaders::Sprite());  // texture*color*_Tint
// BuiltinShaders::Line()          - линии/Debug/ShapeRenderer (_MainTex=white)
// BuiltinShaders::FinalPost()     - финальный проход в backbuffer (keyword'ы, см. "HDR")
// BuiltinShaders::Blit()          - копия текстуры 1:1 (Graphics::Blit без материала)
// BuiltinShaders::SDFText(layout) - SDF-текст (вершина шире Vertex → layout явно)
```

### Mesh + Primitives

```cpp
auto mesh = Graphics::Mesh::Create(std::span{verts});
mesh->SetMaterial(mat);
mesh->Draw();

// Или через Primitives
namespace P = Fire2D::Graphics::Primitives;
auto tri  = P::Triangle(a, ca, b, cb, c, cc);              // z=0
auto quad = P::Quad(Rect{-0.5f, -0.5f, 1, 1}, {1, 1, 1, 1}); // z=0, единый Quad (2D, fullscreen)
// 3D (VertexLit, + нормаль): P::LitCube / LitSphere / LitPlane / LitQuad -
// для SimpleLit / Unlit, см. "3D-модели и освещение".
```

### SpriteBatch (низкоуровневый, ручной)

Используй когда нужен полный контроль (кастомные системы частиц). Для обычных объектов - `AddComponent<SpriteRenderer>`.

```cpp
Graphics::SpriteBatch batch(2000);
batch.Begin();
batch.Draw(sprite);
batch.End();
```

---

## Шейдер GLSL ES 3.00

```glsl
// Vertex
#version 300 es
precision highp float;
layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
uniform mat4 u_ViewProj;   // engine built-in - ставится автоматически
out vec2 v_UV;
out vec4 v_Color;
void main() {
    v_UV = a_UV; v_Color = a_Color;
    gl_Position = u_ViewProj * vec4(a_Pos, 0.0, 1.0);
}

// Fragment
#version 300 es
precision mediump float;
in vec2 v_UV; in vec4 v_Color;
uniform sampler2D u_MainTex;
uniform vec4      u_Tint;
out vec4 o_Color;
void main() { o_Color = texture(u_MainTex, v_UV) * v_Color * u_Tint; }
```

**Engine built-in uniforms** (ставятся в `Shader::Bind()` автоматически из MainCamera):
- `mat4 u_ViewProj`, `u_View`, `u_Projection`
- `mat4 u_InvViewProj` - inverse(ViewProj), clip(NDC)→world. Для post-fx screen→world
  (вода и т.п.): `float2 world = mul(u_InvViewProj, float4(uv*2-1, 0, 1)).xy`
- `vec3 u_CameraPos` - мировая позиция камеры (Unity `_WorldSpaceCameraPos`)
- `vec3 u_CameraForward`, `vec3 u_CameraUp` (perspective billboarding / skybox)
- `vec2 u_NearFar` + fov/aspect в `u_NearFarFovAspect` (depth recovery в шейдерах)
- `mat4 u_Model` - per-draw MODEL (Unity UNITY_MATRIX_M). MeshRenderer ставит TRS
  объекта; identity для batched sprite/line. 3D-шейдер: `mul(u_ViewProj, mul(u_Model, pos))`

### Depth texture (`_CameraDepthTexture`, Unity-style)

Глубина непрозрачной сцены в шейдерах - для soft particles, depth-fog, outline,
DoF, soft-intersection. Аналог Unity `Camera.depthTextureMode` + `_CameraDepthTexture`.

```cpp
cam->depthTextureMode = BaseCamera::DepthTextureMode::Depth;   // None (дефолт) = выкл
```

Включает снятие opaque-depth **после Pass1** (между opaque и transparent) в
sampleable depth-текстуру (как `_SceneColor`-grab, но DEPTH через `BlitDepth`).
Доступна И transparent-материалам (soft particles/вода), И post-fx (fog/outline).
`None` = нулевая цена (byte-identical). Форсит scene→RT (как linear/post/refraction).

В шейдере (объяви texture-property + сэмпли + линеаризуй):
```hlsl
properties { _CameraDepthTexture ("Camera Depth", 2D) = "white" {} }  // engine-driven, дефолт far
// ...в FS, screen-UV как у _SceneColor (clip.xy/clip.w*0.5+0.5):
float raw      = _CameraDepthTexture.Sample(_CameraDepthTexture_sampler, suv).r; // window-depth [0,1]
float sceneEye = LinearEyeDepth(raw);     // -> eye-дистанция (мир. ед.)
float ownEye   = LinearEyeDepth(i.pos.z); // i.pos = SV_POSITION в FS = своя window-depth
float edge     = 1.0 - saturate((sceneEye - ownEye) / _EdgeWidth);  // soft intersection
```
- `_CameraDepthTexture` - engine-driven (как `_SceneColor`/`_PostFxMask`): движок
  биндит сам; bind-by-name (no-op без сэмплера); дефолт "white" = far (depth 1.0).
- **`LinearEyeDepth(d)` / `Linear01Depth(d)` инжектит Fire2DShaderc** при ссылке на
  имя (из `u_NearFarFovAspect` near/far). Сырой depth + хелперы (Unity-parity), без
  ABI-бампа. **Backend-независимо** (НЕ RHI-leak): сэмпл = window-depth `[0,1]` на
  любом бэкенде, и для данной дистанции window-depth тождественен при GL `[-1,1]` и
  D3D/Vulkan/Metal `[0,1]` клипе (depth-range нормализует разные NDC) → формула =
  чистая `near/far`, `fn/(f-d(f-n))`. Допущение - non-reversed projection (инвариант
  обоих режимов `Mat4::Perspective`); reversed-Z для precision потребовал бы CPU-
  считанный `ZBufferParams` (Unity-путь). Perspective (для ortho глубина уже линейна).
- RHI: `RenderTargetDesc::depthAsTexture` (Depth24Stencil8 sampleable) +
  `IRenderTarget::DepthTexture()` + `IRenderDevice::BlitDepth`. Класс `DepthGrab`
  (зеркало `SceneColorGrab`). sceneRT при depth-mode получает stencil
  (DEPTH24_STENCIL8) для format-match блита.
- Демо: `demos/DepthDemo` (soft-intersection "силовой щит" над колеблющимися
  кубами; **1** = depthTextureMode On/Off A/B).
- v1 ограничения: только `Depth` (не DepthNormals/MotionVectors); авто-детект по
  материалу (как `NeedsSceneColorGrab`) отложен - включается явным `depthTextureMode`.
- **Материалы мешей** (MeshRenderer и любые свои) получают `_CameraDepthTexture` /
  `_SceneColor` сами: захваты кадра - ещё и глобальные текстуры (`SetGlobalTexture`), а
  глобальная перекрывает значение по умолчанию из `properties` (не заданное `SetTexture`).
  Target-камеры (отражение, мини-карта) захватов не видят - пусто, значение по умолчанию.
  Soft particles / мягкое пересечение луча прожектора с полом - так.

---

## Render passes - единый Renderer-проход (Unity-like 3-bucket)

`Scene::Render` собирает ВСЕ `Renderer`-компоненты сцены (полиморфно, через
ForEachComponent + dynamic_cast - БЕЗ спецкейса SpriteRenderer), партиционирует
по `Renderer::RenderQueue()` и рисует через `Renderer::Render(RenderContext&)`
в отсортированном порядке `(sortingLayer, sortingOrder, depthKey, instantiate)`:

| Pass | Queue | DepthState | Sort | Что |
|---|---|---|---|---|
| 1. **Opaque** | <2500 | test+write | front-to-back | Tilemap (Background q1000), voxel chunks, 3D-меши, cutout |
| 2. **Transparent** | >=2500 | test only | back-to-front | Спрайты (default), мировые Line/Shape, particles, Canvas UI (q4000) |
| 3. **UI / overlay** | — | off | last | Debug:: overlay (поверх всего) |

Существующие 2D-сцены: материалы default'ятся в `renderQueue=3000` -> transparent
bucket -> painter-sort + depth-test-on/write-off = прежний визуал.

### Renderer / RenderContext (Unity-style базовый рендерер)
- **`Renderer : Component`** (`Scene/Renderer.h`) - база с `sortingLayer`/
  `sortingOrder`/`enabled`/`material`(sharedMaterial), `RenderQueue()`,
  `WorldBounds()` (границы для отсечения, см. ниже), `Render(RenderContext&)`. Наследники:
  `SpriteRenderer`, `LineRenderer`, `MeshRenderer`, `ShapeRenderer`,
  `TilemapRenderer`, + внутренние `CanvasRenderer` (UI overlay q4000) и
  `ParticleSystemRenderer` (auto-добавляется ParticleSystem'ом). **sortingLayer/
  sortingOrder на Renderer (Unity-parity), НЕ на GameObject** (старое
  `GameObject::sortingLayer` УДАЛЕНО - HARD BREAK).
- **`RenderContext`** (`Graphics/RenderContext.h`) - сервисы прохода: `Sprites()`/
  `Lines()` медиируют sprite-батч + мировой line-батч (переключение sprite<->line
  авто-флашит другой → painter-order); `FlushBatches()` (tilemap/mesh - дренит
  оба); `device`/`camera`/`renderAlpha`.
- **Батчинг сохранён**: подряд идущие спрайты коалесцируются; не-батчируемый
  рендерер (TilemapRenderer/mesh) зовёт `ctx.FlushBatches()` затем свой draw.
- **Line/Shape - WORLD-рендереры**: сортируются вперемешку со спрайтами (могут
  быть ЗА спрайтом, не overlay). `Debug::` - отдельный always-on-top overlay
  (`m_LineBatch`, флаш последним). Tilemap - `TilemapRenderer`-компонент
  (Background q1000 + низкий слой = позади всего).
- **`GameObject::OnRender`/`OnPreRender` УДАЛЕНЫ** - всё, что рисует, теперь
  Renderer-subclass + AddComponent. Никакого legacy direct-draw пути.
  `Application::OnRender` - отдельный инфра-оверлей (ImGui/debug HUD на уровне
  приложения), остаётся.

### Frustum culling (отсечение по пирамиде видимости)

`Scene::Render` для каждой камеры не рисует рендереры, чей `WorldBounds()` целиком
вне `cam->ViewFrustum()`. Работает для ortho и perspective, с поворотом камеры и
`projectionOverride`; камеры с `targetTexture` отсекают своей пирамидой.

```cpp
// Контракт Renderer (Unity Renderer.bounds): мировой AABB ТОГО, ЧТО РИСУЕТ Render.
std::optional<Math::Bounds> WorldBounds() const override;
//   - поза отрисовки (RenderPosition/RenderRotation при Graphics::RenderAlpha()),
//     толщина/miter-углы линий - что не в боксе, пропадёт у края экрана;
//   - плоская геометрия - нулевая толщина по оси; нет геометрии - бокс-точка;
//   - std::nullopt - границ нет, НЕ отсекается (UI-оверлей, immediate-mode,
//     геометрия от камеры).
cam->frustumCulling = false;                 // рисовать всё (A/B, своя проекция); дефолт true
const RenderStats& st = scene.LastRenderStats();   // st.rendered / st.frustumCulled
```
- Встроенные: Sprite - те же углы, что у батча (`Graphics::ComputeSpriteCorners`,
  2D / 3D / legacy perspectiveStrength); Line/Shape - тесселированные точки +
  `Graphics::LineStrokeOutset` (miter до miterLimit полутолщин), z = 0; Text - глифы
  с поворотом и курсивом (SDF в z = 0); Mesh - `Bounds()`; Tilemap - занятые чанки,
  z = 0. `nullopt`: ParticleSystem, Canvas, TextRenderer с пиксельным шрифтом и
  `pixelSnap` (его масштаб выбирает камера).
- Без камеры (headless) или `frustumCulling = false` - рисуется всё. Тест
  консервативный (бокс у ребра пирамиды может считаться видимым), NaN - видим.
- **HARD BREAK (2026-11)**: `WorldBounds()` был `Math::Rect` (и не использовался).
  Свои наследники `Renderer`: `std::optional<Math::Bounds>`; старое `return Rect{}`
  ("нет границ") → `return std::nullopt;` (НЕ `Bounds{}` - бокс-точка в начале
  координат отсечётся, когда начало координат уйдёт из кадра).
- Гарантия - RenderTests FrustumCulling: сцена из всех рендереров шире кадра, три
  камеры (ortho, повёрнутая, perspective под углом) - кадр с отсечением и без
  совпадает байт в байт.

Render queue **Unity-parity**: `Material` берёт очередь из `tags { "Queue" = ... }`
шейдера (Background=1000/Geometry=2000/AlphaTest=2450/Transparent=3000/Overlay=4000
+ оффсет "Geometry+10"; НЕТ тега → Geometry). Built-in Sprite/Line/SDF/Refraction =
Transparent, SimpleLit/Unlit = Geometry. Material дефолтит `renderQueue=-1` ("из
шейдера"); `mat->SetRenderQueue(q)` - override на инстанс, `SetRenderQueue(-1)` -
вернуть к шейдеру. То есть opaque-меш (SimpleLit/Unlit) **автоматически** в opaque-
бакете - явный SetRenderQueue не нужен. Shader-baked depth state перебивает runtime
`device.SetDepthState(...)` (Unity-pattern).

Для Phase 3 voxel chunks: шейдер с `tags { "Queue" = "Geometry" }` (opaque), плюс
с `ZWrite On, ZTest LEqual` (Unity-style depth state bake'ится в pass).
RHI runtime override через `device.SetDepthState(...)` доступен (внутри
Scene::Render вызывается per pass), но текущая семантика - shader-baked
depth state PEREVA**живёт** runtime override (Unity-pattern). Voxel-шейдеры
будут декларировать свой ztest/zwrite напрямую.

Единый вершинный стандарт (после унификации Vertex2D/Vertex3D):
- **`Vertex`** (Vec3 pos + Vec2 uv + Color, 36B) - ВСЁ: SpriteBatch, LineBatch,
  Primitives, world-mesh, fullscreen-NDC квады (present/post/mask, z=0). Шейдер:
  `float3 a_Pos : POSITION`. Один стандарт - нет vec2/vec3-путаницы.
- **`VertexSDFText`** (+ per-vertex `weight` для bold) - ЕДИНСТВЕННОЕ исключение:
  UI SDF-текст (SDFTextBatch). Шире стандартного Vertex, поэтому отдельный
  (шейдер SDF_Text по-прежнему `float2 a_Pos`).
- **`VertexLit`** (3D: pos, normal, uv, color, tangent `Vec4`; 64 B) - модели `.fmesh`,
  `Primitives::Lit*`, встроенные 3D-шейдеры.

**Шаг вершины - у меша, не у шейдера** (как Unity: раскладку задаёт меш): буфер вершин
знает свой шаг (`RHI::BufferDesc::stride`, `IBuffer::Stride()`; `Mesh::Create` ставит размер
вершины), отрисовка берёт его, а шейдер читает по своим смещениям. Шейдер может объявить
только начало вершины: тень / глубина-нормали / свой unlit на `VertexLit` объявляют pos,
normal, uv, color - и работают с 64-байтной вершиной. Буфер без шага (0) - шаг из шейдера.

---

## GPU Instancing (Phase 2)

Unity-parity static-style API для many-dynamic-objects (мобы, projectiles,
items). Один draw call на 1024 instance'а.

```cpp
// Game-side: build per-instance Mat4 array.
std::vector<Math::Mat4> instances;
for (int i = 0; i < 5000; ++i) {
    instances.push_back(Math::Mat4::TRS(positions[i], rotations[i], {1,1,1}));
}

// Draw - auto-chunks при >1024 instances.
Graphics::DrawMeshInstanced(*cubeMesh, *litMaterial, instances);   // SimpleLit / Unlit - вариант INSTANCING_ON сам
// 5000 cubes -> 5 draw calls (4×1024 + 1×904). Без instancing'а - 5000.
```

**Архитектура:**
- `Mat4 u_InstanceModels[1024]` в `InstanceConstants` UBO (binding=2),
  64KB - GLES3 / WebGL2 максимум.
- Shader через `SV_INSTANCEID` + `GetInstanceModel(int id)` helper читает
  свой Mat4 (HlslInjector auto-инжектит cbuffer + helper когда видит
  `u_InstanceModels` или `InstanceConstants` в коде шейдера).
- `Graphics::DrawMeshInstanced(mesh, mat, span<Mat4>)` - chunked auto-dispatch.
- RHI: `IRenderDevice::DrawIndexedInstanced(indexCount, instanceCount, ...)`
  + `SetVertexAttribDivisor(loc, divisor)` (GLES3 core, no extension).

**Встроенные 3D-шейдеры** (как URP Lit + Simple Lit + Unlit) - все на `VertexLit`, все работают
и с MeshRenderer (`u_Model`), и с instancing (вариант `INSTANCING_ON` включает
`DrawMeshInstanced` сам - один материал на оба пути):
- `BuiltinShaders::Lit()` - PBR (GGX) с картами metallic-roughness / occlusion / emission (см. "Lit");
- `BuiltinShaders::SimpleLit()` - освещаемый Blinn-Phong (см. "SimpleLit");
- `BuiltinShaders::Unlit()` - без света: `_MainTex * цвет вершин * _Tint`, `ALPHA_TEST`
  (`_Cutoff`); тень отбрасывает и в экранный AO попадает встроенными проходами.
Свой шейдер для instancing: `u_InstanceModels[SV_InstanceID]` под `#ifdef INSTANCING_ON`
(`#pragma multi_compile _ INSTANCING_ON`) - как у встроенных.

**HARD BREAK (2026-11)**: `BuiltinShaders::Standard()` (unlit, только instancing),
`BuiltinShaders::Mesh()` (unlit, только MeshRenderer) и `Primitives::Cube` (unlit `Vertex` с
запечённым тоном граней) удалены -> `BuiltinShaders::Unlit()` (или `SimpleLit()` со светом)
+ `Primitives::LitCube`; квад под 3D-шейдер - `Primitives::LitQuad` (XY, нормаль +Z).
Меш с раскладкой `Vertex` встроенные 3D-шейдеры не рисуют - только свой шейдер.

**`MeshRenderer` Component** (Unity single-mesh) - РЕАЛИЗОВАН: рисует свой Mesh в
общем sorted-проходе, уважает transform объекта через per-draw `u_Model`
(встроенные SimpleLit / Unlit или кастом-шейдер с `mul(u_Model, pos)`).

**Что отложено** (см. [[project_phase_25_and_x_deferred]] в auto-memory):
- Auto-batching `MeshRenderer`'ов с shared mesh+material - Phase X
- `Material::enableInstancing` flag - вместе с Phase X

**Демо**: `demos/InstancingDemo` - 17×17×17 = 4913 освещённых кубов (LitCube + SimpleLit,
солнце + ambient) в perspective-камере, каждый со своим phase-offset spin'ом. 5 draw calls
на 4913 кубов.

**No shader binary version bump** (Phase 2 не трогает EngineConstants UBO -
`InstanceConstants` отдельный binding=2, opt-in). v10 (Phase 1) остаётся.

## 3D-модели и освещение (Fire2DMeshc + Light + SimpleLit)

Модели из **glTF/GLB, FBX и OBJ** пекутся offline в `.fmesh`, рантайм только
копирует вершины в GPU. Освещение - forward: компоненты `Light` + ambient сцены,
built-in шейдер `SimpleLit`.

### Быстрый старт

```cpp
// assets/Models/Ship.fbx (+ текстуры рядом) - fire2d_add_assets сам запечёт в .fmesh.
auto model = Assets::LoadModel("fres://Models/Ship");   // меш + материалы (Lit / SimpleLit) + текстуры
auto* ship = Instantiate<GameObject>();
ship->AddComponent<MeshRenderer>()->SetModel(*model);   // materials[i] рисует сабмеш i

auto* cam = Camera::CreatePerspective(*this, 55.0f);
cam->SetPosition({ 0, 3, 8 }).LookAt({ 0, 1, 0 });

Light::CreateDirectional(*this, Quat::Euler(-50, -30, 0), Color::Hex(0xFFE8C8FF), 1.1f);  // солнце
Light::CreatePoint(*this, { 2, 1, 0 }, /*range*/ 6.0f, Color::Red(), /*intensity*/ 3.0f);
renderSettings.ambientSkyColor = Color::Hex(0x5A6E8CFF);   // Scene::renderSettings (Unity RenderSettings)
```

### Импорт - Fire2DMeshc → `.fmesh`

| Исходник | Библиотека (только в туле) | Перевод |
|---|---|---|
| `.gltf` (+`.bin`) / `.glb` | cgltf | без перевода осей (glTF = движок); linear-факторы → sRGB; материал PBR: base, metallic-roughness, occlusion (+ strength), emission, нормали (+ scale) |
| `.fbx` (binary + ASCII) | ufbx | любые оси/единицы → Y-up + метры (UnitScaleFactor, UpAxis); PBR-материал (Stingray PBS, Physical...) - PBR; карты AO, эмиссии, нормалей (NormalMap, сила - BumpFactor) |
| `.obj` (+`.mtl`) | ufbx | Y-up как есть; Kd/Ks/Ns/map_Kd → материал |

Что делает тул: запекает иерархию узлов в одну геометрию пространства модели
(зеркальные узлы - разворот обхода), триангулирует n-угольники, достраивает
нормали (glTF без NORMAL - плоские по спеке, FBX/OBJ - ufbx), переводит UV в
top-down движка (FBX/OBJ: `v = 1 - v`), группирует треугольники по материалу в
**сабмеши**, считает тангенты MikkTSpace (по углам, до сварки - см. "Карты нормалей"),
сваривает вершины, считает bounds, u16-индексы если <= 65536 вершин.

Текстуры материала (base color, metallic-roughness, occlusion, emission, нормалей): **встроенные** в
исходник (GLB, data-URI, FBX embedded) - вшиваются в `.fmesh`; **внешние** - ССЫЛКОЙ (путь от
папки модели), картинка пекётся своим `.ftex` рядом (`fire2d_add_assets`). Файл вне
`ASSET_ROOT` или `embed_textures true` - вшивается. Вшитые загружаются в пространстве своей
роли сами (цвет - sRGB, данные и нормали - linear); под linear-пайплайном внешним картам цвета
(base, emission) нужен `srgb true` в `.meta`, картам данных и нормалей - нет (по умолчанию linear).
- **PBR** (`ModelMaterial::physicallyBased`): материалы glTF и PBR-материалы FBX - их рисует
  встроенный `Lit`; Phong / Lambert FBX и OBJ - `SimpleLit`. Карты - в раскладке glTF:
  metallic-roughness (G - roughness, B - metallic; упакованная ORM - одна текстура и для
  occlusion), occlusion (R) + strength, emission (* цвет эмиссии). Все карты - по UV base color
  (в вершине один UV: карта с другим TEXCOORD - warning). Раздельные roughness / metalness
  карты FBX не импортируются (warning: упакуйте в одну или экспортируйте glTF). Карта нормалей
  (`normalTexture` + `normalScale`) - у Lit и SimpleLit; bump-карта высот FBX не импортируется
  (warning: переведите в карту нормалей).

```cmake
fire2d_add_assets(TARGET MyGame SOURCE_DIR assets)   # .gltf/.glb/.fbx/.obj -> .fmesh
# .mtl и .bin рядом с .gltf - сайдкары (не пакуются). Low-level:
fire2d_add_mesh  (TARGET MyGame ASSET assets/Ship.fbx [SCALE 0.01] [EMBED_TEXTURES] [ASSET_ROOT assets])
fire2d_add_meshes(TARGET MyGame SOURCE_DIR assets/Models)
```
`.meta`: `scale 0.01` (поверх перевода единиц), `embed_textures true`,
`include` / `exclude` / `exclude_shape` / `uv_discard` / `weights_from` (см. "Скинированные модели").
**depfile**: тул пишет зависимости (`.bin`, `.mtl`, файлы текстур) - правка
любой перекукит модель (Ninja/Make, `DEPFILE` в add_custom_command).
Путь найденной текстуры - с регистром как на диске (FBX пишет `textures/x.png`,
папка - `Textures`: ключи `.fres` регистрозависимы).

```
Fire2DMeshc --input <model.gltf|glb|fbx|obj> --output <out.fmesh>
            [--scale <f>] [--embed-textures] [--asset-root <dir>]
            [--include <pattern>]... [--exclude <pattern>]...      # меши по имени узла, * ?
            [--exclude-shape <pattern>]... [--uv-discard <mesh>=<u>,<v>]...
            [--weights-from <mesh>=<source>[,<m>]]...                 # веса одежды - с кожи
            [--depfile <path>] [--verbose]                         # verbose: меши, кости, шейпкеи
```

Формат v4 (раскладка - `Fire2D/IO/Mesh/Layout/FmeshHeader.h`, читает и пишет только
`IO/Mesh/ModelSerialization.h`, header-only, общий с тулом):
`FmeshHeader` (128 B, magic `F2MS`) + `FmeshVertex[]` (= `VertexLit`, 64 B, с тангентом) +
индексы u16/u32 + `FmeshSubMesh[]` + `FmeshMaterial[]` (84 B: имя, baseColor,
emission, smoothness, metallic, specular, alphaCutoff, alphaMode, doubleSided, флаги (PBR),
индексы текстур base / metallic-roughness / occlusion / emission / нормалей, occlusionStrength,
normalScale) +
`FmeshTexture[]` + пул строк + встроенные картинки; у
скинированной модели ещё `FmeshBone[]` (116 B: имя, родитель, локальная TRS
покоя, inverseBind по столбцам), `FmeshSkin[vertexCount]` (24 B: 4 кости + веса),
`FmeshBlendShape[]` + `FmeshBlendShapeDelta[]` (28 B: вершина, смещения позиции
и нормали) и второй UV (`FmeshFlags::HasUv1`, float2 на вершину).
`IO::ReadModelData` валидирует ВСЁ (секции, индексы < vertexCount, сабмеши, ссылки,
родитель кости раньше неё, кости весов и вершины шейпкеев в диапазоне).
**HARD BREAK (2026-11)**: v1 → v2 (заголовок 96 → 128 B), v2 → v3 (материал 60 → 76 B: карты
PBR), v3 → v4 (вершина 48 → 64 B: тангент; материал 76 → 84 B: карта нормалей) - `.fmesh`
перекукиваются (в дереве - сами при сборке), старые бандлы - перепаковать.
Структуры формата - на голых `float[]`, не `Color`/`Vec3`: раскладка файла
заморожена независимо от рантайм-типов (как у остальных форматов IO).

### Данные модели (`IO::ModelData`) - как в Unity, рантайм о файлах не знает

`Graphics::Mesh` / `Graphics::Model` создаются из **данных** (CPU, любой поток);
раскладку `.fmesh` знает только сериализация - импортёр пишет, движок читает.
```cpp
IO::ModelData data;                                     // всё, что хранит модельный ассет
IO::ReadModelData(bytes.data(), bytes.size(), data, &error);
std::vector<uint8_t> file = IO::WriteModelData(data);   // импортёр (Fire2DMeshc) пишет так же

// data.mesh (IO::MeshData, Unity Mesh.MeshData): vertices (VertexLit: UV сверху вниз,
// цвет author, тангент), indices (u32), subMeshes, bounds, uv2, bindposes, boneWeights,
// blendShapes + blendShapeDeltas; RecalculateBounds(), RecalculateTangents(), IsValid(&error).
// data.materials (IO::ModelMaterial - описание из файла, baseColorTexture - индекс),
// data.subMeshMaterials, data.textures (IO::ModelTexture: вшитые байты или путь), data.bones.
auto mesh  = Graphics::Mesh::Create(data.mesh, "Ship");          // UV под бэкенд, цвет в render-space
auto model = Graphics::Model::Create(data, mesh, resolveTexture); // скелет, текстуры, SimpleLit

// Процедурный меш - тот же путь (UV сверху вниз, без ручного переворота под GL):
IO::MeshData m; m.vertices = { ... }; m.indices = { 0, 1, 2 };
m.RecalculateBounds(); m.RecalculateTangents();   // тангенты - под карту нормалей
auto tri = Graphics::Mesh::Create(m);
```
- Файлы (`IO/Mesh/`): `MeshData.h`, `ModelData.h`, `ModelMaterial.h`, `ModelTexture.h`,
  `ModelSerialization.h` (чтение/запись, проверка), `Layout/FmeshHeader.h` (байты файла).
- Запись пишет AABB вершин и индексы u16 до 65536 вершин; файлы импортёра после перехода
  на `WriteModelData` - байт в байт прежние (ассеты не перекукиваются).
- **HARD BREAK (2026-11)**: `Mesh::FromMemory` / `FromFmesh`, `Skeleton::FromFmesh`,
  `Model::FromFmesh`, `IO::FmeshView` / `ParseFmesh` (`IO/Mesh/Fmesh.h`) удалены ->
  `IO::ReadModelData` + `Mesh::Create(data.mesh)` / `Model::Create(data, ...)` (по пути -
  `Assets::LoadMesh / LoadModel`). `Graphics::ImportedMaterial` -> `IO::ModelMaterial`
  (`baseColorTexture` - индекс): текстура - `model->TextureAt(info.baseColorTexture)`,
  материал - `model->CreateMaterial(info)`. `AssetManager::LoadModel(path, bytes)` ->
  `LoadModel(path, IO::ModelData)`. `Graphics::SubMesh` - в своём `Graphics/SubMesh.h`.

### Рантайм: Mesh / Model / MeshRenderer

```cpp
auto mesh  = Assets::LoadMesh ("fres://Models/Ship");   // только геометрия (Graphics::Mesh)
auto model = Assets::LoadModel("fres://Models/Ship");   // + materials (по сабмешам) + importedMaterials
model->importedMaterials[0].baseColor;                  // описание из файла (IO::ModelMaterial)
model->importedMaterials[model->subMeshMaterials[i]];   // материал файла сабмеша i
model->TextureAt(info.baseColorTexture);                // его текстура (null - нет)
auto mat = model->CreateMaterial(info);                 // свой экземпляр: Lit (PBR) / SimpleLit + карты

mesh->SubMeshCount(); mesh->GetSubMesh(i);              // Unity SubMeshDescriptor
mesh->GetBounds();                                      // Math::Bounds (AABB пространства меша)
mesh->DrawSubMesh(i, *material);

auto* mr = AddComponent<MeshRenderer>();
mr->mesh      = mesh;
mr->materials = { matA, matB };   // Unity sharedMaterials; null/пусто -> общий mr->material
mr->Bounds();                     // мировой AABB (Unity Renderer.bounds)
```
- Сабмеши рисуются по очереди своего материала (непрозрачные, затем
  полупрозрачные - `Scene/SubMeshOrder.h`); очередь рендерера - наименьшая из
  материалов: румянец (Transparent) поверх лица (Geometry) того же меша.
- `LoadModel` и `LoadMesh` по одному пути делят меш; материалы модели **общие** для
  всех, кто взял её из кэша - для своего цвета скопируй материал.
- Внешняя текстура модели: `"fres://Models/Ship"` + `"Tex/hull.png"` →
  `fres://Models/Tex/hull`, затем `.../hull.png` (dev с диска).
- UV данных top-down → `Mesh::Create` переворачивает на бэкенде с `IsYFlipped()`
  (как SpriteBatch); цвета вершин - `ColorPipeline::ToRender`.
- `Math::Bounds` (Unity Bounds): `FromMinMax`, `Encapsulate`, `Contains`,
  `Intersects`, `Transformed(Mat4)` (Arvo).
- Manifest: `model "Models/Ship"` → `LoadModel` (sync и async preload).

### Скинированные модели (SkinnedMeshRenderer, Unity-parity)

FBX со скином (аватар, персонаж) Fire2DMeshc пекёт со скелетом, весами (до 4
костей на вершину, по убыванию, сумма 1) и шейпкеями (blend shapes); вершины - в
позе покоя. Рисует **`SkinnedMeshRenderer`**: кости - объекты сцены.
```cpp
auto model = Assets::LoadModel("fres://Avatar/Glaceon");   // model->skeleton (Graphics::Skeleton)
auto* go   = Instantiate<GameObject>();
auto* smr  = go->AddComponent<SkinnedMeshRenderer>();
smr->SetModel(*model);              // sharedMesh + materials + кости-объекты под go (поза покоя)
smr->materials = myMaterials;       // по сабмешам, как у MeshRenderer
smr->FindBone("Head")->transform.localRotation = Quat::Euler(0, 30, 0);   // поза
smr->SetBlendShapeWeight("Blink", 100.0f);                                 // 0..100 (Unity)
smr->sharedMesh->GetBlendShapeIndex("vrc.v_aa");   // + BlendShapeCount / GetBlendShapeName
smr->bones; smr->rootBone;                          // кость i = bindpose i; WeakRef<GameObject>
auto posed = smr->SkinnedMesh();                    // Mesh позы кадра (трассировка, свои проходы)
```
- **Скиннинг на CPU** (`Graphics::Skinning.h`: `ApplyBlendShape` + `SkinVertices`,
  linear blend skinning), раз за кадр (`Time::FrameCount`) при первом обращении
  (отсечение, Render, трассировка), в Dynamic-буфер `Mesh::CreateSkinTarget()`.
  Вершины - в пространстве объекта рендерера: skin = inv(мир рендерера) * мир
  кости * bindpose; рисуется с `u_Model` = мир объекта (как MeshRenderer).
  Границы - по позе кадра. Кость уничтожена отдельно от рендерера (`bones` -
  `WeakRef<GameObject>`) - её вершины в позе привязки, слот остаётся пустым.
  Формат вершины - `VertexLit`: SimpleLit и любые
  lit-шейдеры без правок.
- **Mesh** (Unity Mesh): `GetBindposes()`, `GetBoneWeights()` (`Graphics::BoneWeight`),
  шейпкеи (`Graphics::BlendShape` + `GetBlendShapeDeltas(i)`), CPU-копии
  `GetRestVertices()` / `GetIndices()` / `GetUV2()` (второй UV, top-down - у меша
  со скином/шейпкеями/вторым UV), `SetIndices(indices, subMeshes)` (Unity
  SetTriangles: убрать треугольники).
- **Model**: `skeleton` (`Graphics::Skeleton`: `bones[]` - имя, родитель,
  локальная TRS покоя; `FindBone`), `subMeshMaterials`.
- **Трассировка**: `AddRayTracingInstance(structure, smr)` / `AddRayTracingInstances`
  берут меш позы кадра; BLAS пересобирается каждый кадр.
- **Импорт** (FBX/ufbx): кости = поддеревья арматур, на которые ссылаются
  кластеры включённых мешей (с костями без весов - концевые, узел арматуры);
  родитель раньше ребёнка. Меш без скина под костью - целиком на эту кость.
  Перевод единиц - в переносы (кости без масштаба). Тул сверяет позу покоя с
  позой привязки (warning при расхождении - verbose называет кость). Шейпкеи -
  каналы по имени (одноимённые из разных мешей сливаются, в-between формы
  игнорируются), смещения < 0.01 мм отбрасываются (шум экспорта).
- **Фильтры** (`.meta` / `fire2d_add_mesh` / CLI) - аватары VRChat с несколькими
  нарядами в одном FBX:
  ```
  include       Body Blush "Sporty_*"        // меши по имени узла; невидимый - если назван явно
  exclude       "Debug_*"
  exclude_shape VagOpen AnusOpen             // не запекать шейпкеи
  uv_discard    Body=0,2 Body=0,1 Sporty_Thighhighs=1,0   // UDIM discard (Poiyomi)
  weights_from  Sporty_Accessories=Body      // веса скина ошейника - с кожи шеи
  ```
  `uv_discard <mesh>=<u>,<v>` - треугольник меша выпадает, если любая его вершина
  во втором UV в плитке (floor(u), floor(v)) исходника (v вверх); одна плитка на
  значение (`;` режет список CMake).
  `weights_from <mesh>=<source>[,<метры>]` - перенос весов (Blender Data Transfer):
  вершина меша берёт веса ближайшей точки поверхности source (интерполяция по
  треугольнику, 4 крупнейших) - одежда гнётся вместе с кожей и не протыкается ею
  (у автора веса чуть разные, зазор - миллиметры). Не трогаются вершины дальше
  `<метры>` (по умолчанию 0.01) и с весом в основном на костях, которых у source нет
  (ленты, юбка на своих цепях физики). Итог - в `--verbose` ("168 of 656 points").
- Тесты: EngineTests `Skinning` (фикстура `tests/EngineTests/meshes/Skinned.fbx`:
  скелет, веса, шейпкей, uv1, фильтры, перенос весов, битые секции, CPU-скиннинг), RenderTests
  `SkinnedMesh` (кости-объекты, поза меняет пиксели и границы, шейпкей, SetIndices).
- v1 нет: GPU-скиннинг, анимационных клипов (позу задаёт код / ретаргетинг),
  dual quaternion, glTF skins, in-between шейпкеев, нормалей шейпкеев "Calculate".

### Вторичная анимация - SpringBone (уши, хвост, волосы, ленты)

Модель PhysBone VRChat (Advanced) / DynamicBone: компонент на корневой кости цепи
качает её и потомков поверх анимации; значения PhysBone из Unity переносятся как есть.
```cpp
auto* ear = smr->FindBone("EarUp_1_L")->AddComponent<SpringBone>();
ear->pull = 0.209f; ear->momentum = 0.722f; ear->stiffness = 0.18f; ear->immobile = 0.65f;
ear->radius = 0.07f; ear->endpoint = { 0, 0.06f, 0 };
ear->maxAngle = 180.0f; ear->maxAngleCurve = { { 0, 0.153f }, { 0.011f, 0.268f } };   // корень ~27, дальше ~48
ear->radiusCurve = { { 0, 0.32f }, { 1, 0.18f } };
auto* head = smr->FindBone("Head")->AddComponent<SpringBoneCollider>();
head->shape = SpringBoneColliderShape::Capsule;          // или Sphere
head->center = { 0, 0.09f, 0.03f }; head->radius = 0.12f; head->height = 0.34f;
head->rotation = Quat::AngleAxis(-90, { 1, 0, 0 });      // ось капсулы - rotation * Y
ear->colliders.push_back(head);
ear->ResetSimulation();                                  // телепорт / перемотка
```
- Кончик каждой кости - частица (verlet), за шаг: `momentum` (доля скорости - PhysBone
  Momentum / Spring), `gravity` (в g вдоль `gravityDirection`), `pull` (доля пути к
  позе), `stiffness` (кончик не дальше `2 * (1 - stiffness)` длины кости от позы, как
  DynamicBone), `maxAngle` (конус от позы, >= 180 - без предела), длина кости,
  `colliders` с `radius`. Поворот кости - на свою частицу (`Quat::FromToRotation`).
- **Поза - повороты анимации от начала цепи** (как DynamicBone): каждое звено тянется
  к своему направлению из анимации, приложенному к уже рассчитанной позиции звена;
  предел угла - тоже от него. Изгибы звеньев не складываются - цепь не "тряпичная".
- `maxAngleCurve` / `radiusCurve` - множители по положению в цепи (x: 0 у корня ..
  1 у дальнего кончика по длине костей; ломаная, вне точек - крайние значения).
  Угол - по началу кости, радиус - по её кончику.
- `immobile` - доля движения РОДИТЕЛЯ цепи (перенос и поворот), которую частицы
  повторяют без инерции (VRChat Immobile, All Motion): 0 - полная инерция, 1 - как
  приклеена.
- Кость с одним ребёнком тянется к нему; концевая - к `endpoint` (локально, ноль -
  не качается); с несколькими детьми - ветвление (не поворачивается, ветви качаются
  каждая сама; PhysBone multiChildType Ignore). Поза - локальные повороты на `OnStart`.
- `SpringBoneCollider` (как коллайдер PhysBone / Unity CapsuleCollider): шар в
  `center` или капсула с центром `center`, осью `rotation * Y` и ПОЛНОЙ длиной
  `height` (с полусферами). Перенос из Unity (левая система): `x` локальной позиции и
  `y`, `z` кватерниона - с обратным знаком.
- Несколько PhysBone на одной кости - несколько компонентов `SpringBone` с разными
  `ignore` (Hair.Root: задние пряди без ExtBangs + ExtBangs без задних прядей).
- `colliders` / `ignore` - `WeakRef` (уничтоженный коллайдер просто не участвует); звено
  цепи, уничтоженное отдельно (с потомками), не симулируется.
- Параметры - за шаг 1/60 с, пересчитываются по dt (не зависит от FPS, dt <= 0.05).
  Работает в `OnLateUpdate`: после анимации из `OnUpdate`; цепь-родитель создавай
  раньше вложенной.
- Тесты: EngineTests `SpringBone` (гравитация, предел угла и его кривая, изгибы не
  складываются, stiffness, immobile, коллайдеры шар / капсула / повёрнутая капсула,
  ветвление/ignore, сброс).

### Свет и ambient

```cpp
auto* l = go->AddComponent<Light>();
l->type           = LightType::Spot;   // Directional | Point | Spot
l->color          = Color::Hex(0xFFB060FF);   // author-цвет (sRGB), как везде
l->intensity      = 8.0f;
l->range          = 6.0f;              // point/spot
l->spotAngle      = 40.0f;             // полный угол конуса, градусы
l->innerSpotAngle = 25.0f;             // без спада
l->SetEnabled(false);                  // + SetActive объекта - как у Renderer
```
- Направление Directional/Spot - **forward transform'а** (Identity = -Z, как у
  камеры): `Quat::Euler(-90, 0, 0)` - светит вниз.
- Затухание point/spot - **физическое 1/d^2** (как URP) со сглаживанием к нулю
  на `range`: intensity 1 = полная яркость на 1 м. Spot - плавный конус.
- До **16** источников на кадр: directional первыми, затем ближайшие к камере
  (`BuildLightConstants`); больше - warn-once. Поза render-интерполирована.
- `Scene::renderSettings` (Unity RenderSettings, у каждой сцены свои):
  `ambientMode` (Trilight - небо/горизонт/земля по нормали | Flat - `ambientSkyColor`),
  `ambientSkyColor/EquatorColor/GroundColor`, `ambientIntensity`.
- UBO `LightConstants` (binding 3, 1488 B, `Graphics/LightConstants.h`) заливает
  `Scene::Render` перед проходами каждой камеры. `Shader::Bind` гарантирует, что
  блок создан и привязан даже вне сцены (WebGL2 не терпит непривязанный блок).

### Тени - каскадная карта теней (Render::ShadowPass)

Тень направленного света - каскадная карта теней (как Unity/URP), на всех
бэкендах (GL, WebGL2, D3D12). Трассированные тени (DXR) лягут поверх той же
точки - `shadowAttenuation` в `GetLight`.

```cpp
auto* sun = Light::CreateDirectional(*this, Quat::Euler(-50, 30, 0));
sun->shadows          = LightShadows::Soft;   // None (дефолт) | Hard | Soft
sun->shadowStrength   = 0.8f;                 // 0..1
sun->shadowBias       = 1.0f;                 // в ТЕКСЕЛЯХ карты (как URP): от света
sun->shadowNormalBias = 1.0f;                 //   и внутрь по нормали

renderSettings.shadowDistance   = 30.0f;      // от камеры (Unity QualitySettings.shadowDistance)
renderSettings.shadowCascades   = 4;          // 1 | 2 | 4
renderSettings.shadowResolution = 2048;       // сторона карты ОДНОГО каскада
renderSettings.shadowCascade4Split = { 0.067f, 0.2f, 0.467f };   // доли shadowDistance
// renderSettings.shadowCascade2Split = 0.333f;

mr->shadowCastingMode = ShadowCastingMode::TwoSided;   // Off | On (дефолт) | TwoSided | ShadowsOnly
mr->receiveShadows    = false;                         // Renderer: не принимать тени
```
- **Свет**: пока ОДИН - первый включённый `Directional` с `shadows != None`. Point/Spot -
  без теней (следующий шаг).
- **Проход** (`Render::ShadowPass`, `Application` владеет, `RenderPipeline` зовёт ДО всех
  камер кадра): каскады вокруг главной камеры, атлас глубины (1 - плитка, 2 - 2x1,
  4 - 2x2) со сравнением; результат - глобальная текстура `_ShadowMap` + тени в
  `LightConstants` (`Scene::m_ShadowFrame` -> `BuildLightConstants`). Target-камеры
  (`targetTexture`) видят те же каскады главной камеры.
- **Без дрожания**: сфера каскада - по срезу пирамиды камеры, не зависит от её поворота;
  центр - на целых текселях света (`Graphics::ComputeShadowCascades`, `ShadowAtlasLayout`
  - чистая математика, EngineTests `ShadowCascades`). Сфера с запасом под фильтр 3x3.
- **Отбрасывают** `MeshRenderer` и `SkinnedMeshRenderer` (поза кадра) - своим pass'ом шейдера
  `LightMode = ShadowCaster`, если он есть (см. "Свои шейдеры освещения"), иначе встроенным
  `BuiltinShaders::ShadowCaster(twoSided)`; ему нужна раскладка `VertexLit`. Сабмеш с
  полупрозрачным материалом (очередь >= 2500) тени не отбрасывает; материал с `cull Off`
  - двусторонний отбрасыватель; материал с `ALPHA_TEST` - вырез по его `_MainTex`/`_Tint`/
  `_Cutoff`. Свой рендерер: `Renderer::RenderShadowCaster(alpha)` + `CanCastShadows()`.
  Спрайты/линии/UI/instancing тени не отбрасывают. В каскад попадают только
  отбрасыватели, чьи границы задевают цилиндр каскада вдоль света (радиус сферы каскада
  с запасом): дом в другом конце улицы в ближний каскад не рисуется; диапазон глубины
  камеры света - по ним же.
- **Принимают** освещаемые шейдеры: `Light l = GetLight(i, positionWS)` ->
  `l.shadowAttenuation` (SimpleLit умножает свет на него; toon - уводит в ступень тени).
  `receiveShadows = false` - per-draw `u_ReceiveShadows` (EngineConstants, бывший padding).
- **Фильтр**: аппаратное сравнение глубины с билинейной фильтрацией (PCF 2x2); `Soft` -
  9 выборок 3x3 с весами 1-2-1. У `shadowDistance` тень гаснет на последних 10%.
- **Сдвиг против acne** - на стороне отбрасывателя (`ShadowCasterPositionCS`): от света на
  `shadowBias` текселей, внутрь по нормали на `shadowNormalBias` * диагональ текселя *
  (1 - NdotL); `Soft` - x2.5 (радиус фильтра, как URP).
- **RHI**: `RenderTargetDesc::depthCompare` / `RenderTextureOptions::depthCompare` (с
  `depthAsTexture`) - глубина сэмплится со сравнением LessEqual: GL -
  `GL_COMPARE_REF_TO_TEXTURE` (`sampler2DShadow`), D3D12 - сравнивающий сэмплер (бит 7
  ключа сэмплера). `Graphics::SetGlobalTexture(name, tex)` / `GlobalTexture(name)` (Unity
  `Shader.SetGlobalTexture`) - `Material::ApplyPass` привязывает её к sampler'у, который
  материал не задал или оставил значением по умолчанию из `properties`. `Graphics::EmptyShadowMap()` - 1x1 "теней нет" (sampler сравнения
  всегда видит валидную текстуру).
- **ABI**: `LightConstants` 1088 -> 1488 B (`u_ShadowParams`, `u_ShadowAtlasTexel`,
  `u_ShadowFade`, `u_ShadowCasterLight/Bias`, `u_CascadeSpheres[4]`, `u_ShadowMatrix[4]`);
  освещаемый pass получает в таблицу sampler'ов `_ShadowMap` (регистр - за Texture2D-
  свойствами). Формат `.fgs` не менялся; шейдеры в дереве пересобираются сами, старые
  `.fres` работают (без теней) - перекукить.
- Тесты: RenderTests `Shadows` (GL + D3D12: тень под кубом, Hard/Soft, strength,
  receiveShadows, Off, ShadowsOnly, дальность), EngineTests `ShadowCascades`. Демо:
  `demos/ModelDemo` (5 - Soft/Hard/None).

### Экранный AO - SSAO как в URP (Render::DepthNormalsPass + GTAO)

Затенение окружением: стыки, углы, ниши, контакт предмета с полом. Как Unity URP
Screen Space Ambient Occlusion (источник Depth Normals) / HDRP Ambient Occlusion: гасит
**окружающий** свет, прямой - на долю, эмиссия и неон не темнеют. Настройки - override
`AmbientOcclusion` объёма (см. "Volume-система"): можно гуще в помещении, слабее на улице.

```cpp
auto& ao = profile.Add<Graphics::AmbientOcclusion>();   // профиль объёма
ao.intensity.Override(1.0f);               // степень: 0 (дефолт) - выкл., 1 - физично, > 1 - гуще
ao.radius.Override(0.5f);                  // м: дальше соседи не затеняют
ao.directLightingStrength.Override(0.25f); // доля затенения на свет источников
ao.falloff.Override(0.6f);                 // доля радиуса, на которой вклад гаснет к краю
ao.maxDistance.Override(120.0f);           // м: дальше AO плавно гаснет
ao.quality.Override(Graphics::AmbientOcclusionQuality::Medium);   // Low 2x4 | Medium 3x6 | High 4x8
ao.halfResolution.Override(true);          // GTAO в половине + размытие и повышение
```
- **Кадр** (экранная камера, `RenderPipeline`): до непрозрачного прохода -
  `Render::DepthNormalsPass` (непрозрачные `MeshRenderer` / `SkinnedMeshRenderer` с
  `VertexLit` - `Renderer::RenderDepthNormals`, встроенный `BuiltinShaders::DepthNormals(twoSided)`,
  ALPHA_TEST и cull материала, отбор как у `Scene::Render`, ближние первыми) -> RGBA8 нормаль
  камеры + сэмплируемая глубина -> `Graphics::AmbientOcclusionRenderer`: GTAO (Jimenez 2016,
  срезы x шаги, горизонты по глубине, видимая дуга по нормали; позиция - в центре
  прочитанного текселя) -> двустороннее размытие с весом по глубине -> полное разрешение
  (4 соседа с весом по глубине) -> RGBA8 `r` = на ambient, `g` = на прямой -> глобальная
  `_ScreenSpaceOcclusionTexture` (`Graphics::kAmbientOcclusionTextureName`).
- **Шейдер**: `FragmentLit` применяет сам; ручной цикл - `AmbientOcclusion ao =
  GetAmbientOcclusion(i.pos)` (SV_POSITION; инжект Fire2DShaderc по ссылке) -> `ao.indirect`
  множит `SampleAmbient`, `ao.direct` - свет источников. Нет AO (выключен, target-камеры, вне
  кадра) - белая текстура, без затенения. Полупрозрачные AO не получают: их нет в глубине
  кадра, движок снимает текстуру после непрозрачного прохода. Объект попадает в проход
  глубины-нормалей своим pass'ом `LightMode = DepthNormals` или встроенным (VertexLit).
- Промежуточные цели RGBA16F: без `DeviceFeature::ColorRenderableFloat` AO выключен (warn-once).
- Рендереры без `RenderDepthNormals` (спрайты, тайлы, instancing, свои меши без
  `VertexLit`) соседей не затеняют.
- Профайлер: отрезок `Ambient occlusion` (`Depth normals`, `GTAO`). Шоукейс 4K (3840x2054,
  RTX 3060): ~0.3 мс проход + ~2.5 мс GTAO (Medium, половина).
- Тесты: RenderTests `AmbientOcclusion` (GL + D3D12: затенение у граней куба, нет у
  зеркальной точки (AO не перевёрнут), открытая плоскость и верх куба без изменений,
  полное разрешение, выключенный - кадр как без AO, эмиссия не затеняется,
  directLightingStrength 0 / 1). Демо: `demos/ModelDemo` (7 - вкл/выкл).
- Дальше (план): AO-карты материалов (`.fmesh` occlusion), трассированный AO (DXR) в ту же
  текстуру, запечённый AO и лайтмапы (`.flgt`, запекание в игре `--bake-lighting`, в Release
  не собирается).

### Свои шейдеры освещения - как в URP (FragmentLit, `#pragma lighting`, LightMode)

Как в URP: шейдер описывает поверхность, движок считает свет одной функцией
`FragmentLit` - новые возможности освещения (AO-карты, лайтмапы, тени point/spot) приходят
во все такие шейдеры правкой одного места. Свои проходы тени и глубины-нормалей - pass'ами
с тегом `LightMode`. Подробно - docs/Shaders.md "Освещение и 3D-хелперы" и "Multi-pass".

```hlsl
#pragma lighting Toon                                   // своя модель на источник (необязательно)
float3 LightingToon(SurfaceData s, Light light, InputData input) { ... }

float4 frag(VsOut i) : SV_TARGET {
    SurfaceData s = InitializeSurfaceData();            // albedo 1, metallic 0, smoothness 0.5, specular 0.5,
    s.albedo   = albedo.rgb;                            // occlusion 1, emission 0, alpha 1
    s.emission = glow;
    return FragmentLit(InitializeInputData(i.positionWS, i.normalWS, i.pos), s);
}
```
- **`FragmentLit(InputData, SurfaceData)`** (инжект Fire2DShaderc по ссылке, как URP
  `UniversalFragmentPBR`): непрямой свет модели (`Lighting<Модель>_GI`) * min(экранный AO,
  occlusion) + для каждого источника (`LightInRange` -> `GetLight`, свет * доля прямого AO)
  модель освещения + `emission`.
- **Модели**: по умолчанию `LightingStandard` (Lambert + нормированный Blinn-Phong, F0 =
  `lerp(0.08 * specular, albedo, metallic)` - математика SimpleLit; непрямой -
  `albedo * (1 - metallic) * ambient`). `#pragma lighting PBR` - `LightingPBR`: BRDF как URP Lit
  (`BRDFData` / `InitializeBRDFData(s)`, GGX "minimalist Cook-Torrance", диэлектрик F0 4% +
  диффузный 96%, металл F0 = albedo; блик ограничен 100, как URP на мобильных); непрямой -
  ambient по нормали * диффузный + ambient по отражённому лучу (размыт к нормали
  шероховатостью - вместо отражающих проб) * EnvironmentBRDF URP: гладкий металл в ambient
  не чёрный. `specular` у PBR не участвует.
- **`#pragma lighting Name`** + `float3 Lighting<Name>(SurfaceData, Light, InputData)` (как
  `Lighting<Имя>` у Unity Surface Shaders): своя модель на источник, ambient / AO / тени /
  эмиссия - движковые; необязательно `float3 Lighting<Name>_GI(SurfaceData, InputData)` - свой
  непрямой свет (без затенения: его множит FragmentLit), без неё - как у Standard. Имена
  `Standard` / `PBR` - встроенные. Свои модели могут звать `LightingPBR` / `LightingStandard`
  внутри. Пример - toon аватара шоукейса (`AvatarToon.hlsli`).
- Полный ручной цикл (`GetLight` / `SampleAmbient` / `GetAmbientOcclusion`) остаётся - для
  поверхностей, которые не укладываются в `SurfaceData` (мокрый асфальт: два слоя, отражения).
- **Pass'ы `tags { "LightMode" = "ShadowCaster" | "DepthNormals" }`**: карту теней и проход
  глубины-нормалей рисует сам шейдер (сдвиг вершин, свой вырез, любая раскладка вершин);
  нет такого pass'а - встроенный (VertexLit). Обычная отрисовка берёт только Forward-pass'ы
  (без тега). Хелперы: `ShadowCasterPositionCS`, `EncodeDepthNormals(normalWS, positionWS)`.
  Свой ShadowCaster отбрасывает тень и у полупрозрачного материала; его `cull` - свой
  (`ShadowCastingMode::TwoSided` на него не действует).
- Keyword'ы шейдера - объединение по pass'ам (у ShadowCaster свой `multi_compile`), каждый pass
  берёт свои биты (`Shader::Bind` переводит маску).
- Runtime: `Graphics::ShaderLightMode` (`Graphics/ShaderLightMode.h`), `Shader::PassLightMode` /
  `IsForwardPass` / `FindPass`, `Material::FindPass` / `IsForwardPass`,
  `Mesh::DrawSubMeshPass`; данные - `IO::ShaderPass::tags` (`FindTag`).
- Полупрозрачные материалы экранный AO не получают: `RenderPipeline` снимает его текстуру
  после непрозрачного прохода (как URP для Transparent).
- Тесты: RenderTests `ShaderPasses` (фикстура `CustomPasses.shader`: своя модель через
  FragmentLit, свой ShadowCaster и DepthNormals, keyword только своего pass'а, неизвестный
  LightMode), EngineTests `ShaderBinary` (теги pass'а в `.fgs`).
- **HARD BREAK (2026-11)**: `.fgs` v13 -> v14 (теги pass'а) - шейдеры перекукиваются (в
  дереве и у проектов на движке - сами при сборке), старые `.fres` - перепаковать.
  `PostEffect`/материалы не меняются; `Material::Apply()` берёт первый Forward-pass.

### Lit (`BuiltinShaders::Lit()`) - PBR, как URP Lit

Vertex layout = `VertexLit`, MeshRenderer и instancing (`INSTANCING_ON`), `ALPHA_TEST`, opaque.
Модель - `LightingPBR` (см. "Свои шейдеры освещения"). Свойства (карты - в раскладке glTF,
по первому UV; без назначения - белые):
```cpp
auto mat = std::make_shared<Material>(BuiltinShaders::Lit());
mat->SetTexture("_MainTex", albedo);           mat->SetColor("_Tint", Color::White());
mat->SetFloat("_Metallic", 1.0f);              // metallic = _Metallic * map.b
mat->SetFloat("_Smoothness", 0.8f);            // smoothness = 1 - (1 - _Smoothness) * map.g (glTF roughness)
mat->SetTexture("_MetallicRoughnessMap", orm); // G - roughness, B - metallic
mat->SetTexture("_OcclusionMap", orm);         // R; упакованная ORM - та же текстура
mat->SetFloat("_OcclusionStrength", 1.0f);     // lerp(1, map.r, strength) - только окружающий свет
mat->SetTexture("_EmissionMap", glow);         mat->SetColor("_EmissionColor", HDRColor(Color::White(), 1));
mat->SetTexture("_BumpMap", normalMap);        // карта нормалей (+Y - вверх по картинке, linear)
mat->SetFloat("_BumpScale", 1.0f);  mat->EnableKeyword("_NORMALMAP");   // см. "Карты нормалей"
```
- `Assets::LoadModel` ставит его PBR-материалам (glTF, PBR FBX) с картами из файла; карты
  данных и нормалей грузятся linear, карты цвета - sRGB (`Model::CreateMaterial`; карта
  нормалей включает `_NORMALMAP` сама).
- Отличия от SimpleLit: GGX вместо Blinn-Phong (блик шире у шероховатых, острее у гладких),
  диффузный диэлектрика 96% (F0 4% уходит в блик), отражение окружения (металл и скользящий
  угол в ambient светлее), карта AO материала. `_Specular` нет (metallic workflow).
- Трассировка (`GetHitSurface`) берёт факторы материала, карты metallic-roughness / occlusion
  пока не читает.
- Тесты: RenderTests `Lit (PBR)` (GL + D3D12: GPU == CPU-эталон формул URP - прямой свет в
  лоб и под углом, металл / диэлектрик и roughness по карте, металл в ambient, occlusion
  только окружающий и по strength, эмиссия; LoadModel: шейдер по материалу, sRGB / linear
  карт), EngineTests `Mesh3D` (glTF-фикстура `PbrMaps.gltf` из `PbrMaps.py`: ORM, strength,
  emission, карта нормалей, тангенты, v4).

### Карты нормалей - тангенты MikkTSpace

Как Unity / Blender / glTF: тангенты вершин - **MikkTSpace** (своя реализация алгоритма
Mikkelsen, без сторонних библиотек), карта нормалей - в пространстве касательных, **+Y - вверх
по картинке** (OpenGL / glTF / Blender; DirectX-карты с -Y - перевернуть зелёный канал).
```cpp
// Встроенные Lit и SimpleLit (LoadModel ставит сам по карте файла):
mat->SetTexture("_BumpMap", Assets::LoadTexture("fres://Textures/Brick_normal"));   // linear!
mat->SetFloat("_BumpScale", 1.0f);         // сила наклона (glTF normalTexture.scale)
mat->EnableKeyword("_NORMALMAP");          // без него - нормаль вершины, тангент не читается

// Тангенты своего меша (Unity Mesh.RecalculateTangents):
meshData.RecalculateTangents();            // VertexLit.tangent: xyz - рост U, w - знак битангента
IO::ComputeMikkTangents(positions, normals, uvs, tangents);   // по углам треугольников (IO/Mesh/MeshTangents.h)
```
- **VertexLit.tangent** (`Vec4`, 4-й атрибут): xyz - направление роста U, w = +-1 - знак
  битангента, `B = cross(N, T) * w` смотрит вверх по картинке (зеркальная развёртка - w = -1).
  Тангенты есть у всех `VertexLit`-мешей: Fire2DMeshc считает их при импорте (glTF-атрибут
  TANGENT не читается - MikkTSpace, как советует спека), `Primitives::Lit*` - при создании,
  CPU-скиннинг поворачивает их вместе с нормалью.
- **`IO::ComputeMikkTangents`** - по углам треугольников (до сварки): сварка по точным
  позиции / нормали / UV, вырожденные треугольники (совпавшие позиции) берут тангент той же
  вершины, треугольник без площади в UV примыкает к группе соседа, группы углов вершины - по
  общим рёбрам и ориентации развёртки, тангент группы - сумма направлений U по треугольникам
  с весом угла при вершине. Сверено с MikkTSpace Blender (`mesh.calc_tangents`) угол в угол:
  куб, UV-сфера, Сюзанна, цилиндр, зеркальная развёртка, треугольники без площади в UV.
  **`IO::RecalculateTangents(vertices, indices)`** (и `MeshData::RecalculateTangents`) -
  углы сводятся к вершине индексного меша (среднее, проекция на плоскость нормали, знак -
  большинством; на шве развёртки вершины и так разные).
- **Шейдер** (хелперы инжектит Fire2DShaderc по ссылке, имена Unity):
  ```hlsl
  float4 tangent : TANGENT;                                   // VsIn, после color
  o.tangentWS = ObjectToWorldTangent(model, i.tangent);       // xyz в мир, w * знак det (зеркало)
  float3 nTS  = UnpackNormalScale(_BumpMap.Sample(s, uv), _BumpScale);   // rgb * 2 - 1, xy * scale
  float3 nWS  = TransformTangentToWorld(nTS, CreateTangentToWorld(i.normalWS, i.tangentWS.xyz, i.tangentWS.w));
  return FragmentLit(InitializeInputData(i.positionWS, nWS, i.pos), s);   // нормирует сам
  ```
  Базис - из интерполированных N и T без нормировки (как требует MikkTSpace для точного
  совпадения с запечённой картой).
- `Math::ProjectOnPlane(v, n)` (Unity `Vector3.ProjectOnPlane`) - проекция на плоскость.
- Тесты: EngineTests `Tangents` (фикстура `meshes/MikkTangents.bin` из `MikkTangents.py`
  - эталон Blender по 6 мешам, квад, зеркальный UV, RecalculateTangents, скиннинг),
  RenderTests `Lit (PBR)` (GL + D3D12: ровный тексель = нормаль вершины, наклон вверх по
  картинке - Lambert / GGX от света сверху и снизу, `_BumpScale` 0, повёрнутый объект).
- **HARD BREAK (2026-11)**: `VertexLit` 48 → 64 B (+ `tangent`), `.fmesh` v4; свои меши с
  `VertexLit` получают тангент `(1, 0, 0, 1)` по умолчанию - под карту нормалей зовите
  `RecalculateTangents`. `RHI::IBuffer::Stride()` - новый чистый виртуальный метод.

### SimpleLit (`BuiltinShaders::SimpleLit()`)

Vertex layout = `VertexLit` (pos + normal + uv + color + tangent, 64 B). Properties:
`_MainTex`, `_Tint`, `_Metallic`, `_Smoothness`, `_Specular` (0.5 = F0 4%,
конвенция Blender; 0 - матовый Lambert), `_EmissionColor` (* `_EmissionMap`), `_BumpMap` +
`_BumpScale` (keyword `_NORMALMAP`, см. "Карты нормалей"), `_Cutoff` (+ keyword
`ALPHA_TEST`). Модель: `albedo*(1-metallic)*(ambient + Σ Lambert) + Σ F0*нормированный
Blinn-Phong + emission`, `F0 = lerp(0.08*_Specular, albedo, _Metallic)`,
блеск `exp2(10*smoothness+1)` (как URP). Свет источника * `shadowAttenuation` (тени).
Тонкая обёртка над `FragmentLit` (модель `LightingStandard`): экранный AO - ambient *
`indirect`, свет * `direct`. Opaque, ZWrite, Cull Back.
- **`INSTANCING_ON`**: `Graphics::DrawMeshInstanced` включает вариант сам (Unity
  `multi_compile_instancing`) - ОДИН материал для MeshRenderer и instancing'а.
  Шейдер без этого keyword'а рисуется как раньше. Так же устроен встроенный `Unlit`
  (без света). Есть перегрузка `DrawMeshInstanced(mesh, subMeshIndex, mat, matrices)`.
- Свой освещаемый шейдер: `GetLight`/`SampleAmbient`/`LightingLambert`/
  `LightingSpecular`/`ObjectToWorldNormal`/`GetWorldSpaceViewDir` инжектит
  Fire2DShaderc по ссылке - см. docs/Shaders.md "Освещение и 3D-хелперы".
  Цикл по источникам - с дешёвым отбором `LightInRange(i, positionWS)` (вне range или
  конуса spot - мимо, directional - всегда): `for (...) { if (!LightInRange(li, P)) continue;
  Light l = GetLight(li, P); ... }`. Так делают SimpleLit и шейдеры шоукейса.
- `ObjectToWorldNormal(model, n)` корректен при неравномерном масштабе (для
  TRS: `M3 * n / (длины столбцов)^2`) - отдельная normal-матрица не нужна.

### Освещаемые примитивы (Unity CreatePrimitive)

```cpp
P::LitCube({ 0.5f, 0.5f, 0.5f }, color);   // 24 вершины, нормаль на грань
P::LitSphere(0.5f, 32, 16, color);          // UV-сфера
P::LitPlane({ 10, 10 }, color, { 5, 5 });   // XZ, нормаль +Y, tiles - повтор UV
P::LitQuad({ 1, 1 }, color);                // XY, нормаль +Z (к камере вдоль -Z), Unity Quad
```
Как `.fmesh`: UV top-down (+переворот на GL), цвет в render-space, bounds и тангенты выставлены.
Для встроенных SimpleLit / Unlit и своих 3D-шейдеров. `Quad`/`Triangle` - raw `Vertex`
(2D, полноэкранные проходы, свои шейдеры).

### Ограничения v1

- Тени - только у одного направленного света (Point/Spot - нет); нет анимационных
  клипов (скелет + шейпкеи FBX есть -
  SkinnedMeshRenderer; glTF skins игнорируются - меш в bind-позе), Draco/meshopt
  (тул отказывается).
- Материал: base color, metallic-roughness, occlusion, emission, нормали (Lit; SimpleLit -
  base, emission, нормали); `Blend` рисуется как Opaque, `doubleSided` игнорируется
  (Cull Back); отражающих проб нет - отражение окружения от ambient сцены.
- Карта нормалей: проход глубины-нормалей (экранный AO) и трассировка (`GetHitSurface`) берут
  нормаль вершины; BC5 для карт нормалей нет (пекутся BC7); шейпкеи тангент не сдвигают.
- Иерархия модели запекается в один меш (нет префаба с узлами).
- Свет: один набор на кадр (не per-object), без cullingMask; 16 источников.
- MeshRenderer: очередь рендера - наименьшая из материалов; полупрозрачные
  сабмеши рисуются сразу за непрозрачными того же рендерера (не в общем
  прозрачном проходе). Отсекается по `Bounds()`.

**Демо**: `demos/ModelDemo` - колонна (ASCII FBX, Z-up/см), тор (OBJ + текстура
по ссылке), кристаллы (glTF + .bin, иерархия, эмиссия), солнце + три цветных
point-огня, кольцо instanced-сфер. ЛКМ - орбита, колесо - зум, 1-4 - свет/ambient/кольцо.

---

## Трассировка лучей (DXR) - RayTracingShader + RayTracingAccelerationStructure

Полный конвейер DXR на D3D12: raygen / miss / closest-hit / any-hit, hit-группы,
таблица шейдеров, `DispatchRays`. Руководство - **[docs/RayTracing.md](docs/RayTracing.md)**.
Нет поддержки (GL/GLES, видеокарта без DXR, `FIRE2D_RAYTRACING=0`) -
`Graphics::IsFeatureSupported(RHI::DeviceFeature::RayTracing) == false`, `Build` / `Dispatch` - no-op (`Dispatch`
возвращает false), игра остаётся растровой.

```cpp
auto shader = Assets::LoadRayTracingShader("fres://RayTraced");   // assets/RayTraced.raytrace -> .frt
Graphics::RayTracingAccelerationStructure scene;
Graphics::RenderTextureOptions o; o.colorFormat = RHI::PixelFormat::RGBA16F; o.randomWrite = true;
auto output = Graphics::RenderTexture::Create(w, h, o);

// Каждый кадр (OnLateUpdate, камера уже на месте):
scene.ClearInstances();
AddRayTracingInstances(scene, *GetScene());   // Scene/RayTracingInstances.h: MeshRenderer'ы + свет
scene.Build();                                // BLAS новых сабмешей (кэш) + TLAS
shader->SetAccelerationStructure("_RaytracingAccelerationStructure", scene);
shader->SetTexture("_Output", output);        // RWTexture2D<float4> _Output;
shader->SetColor("_SkyColor", c);             // глобальные переменные шейдера по имени
shader->Dispatch("Raygen", w, h, 1, camera);  // DispatchRaysIndex().xy = пиксель
image->texture = output->AsTexture();
```

- **`.raytrace`** - чистый HLSL с `[shader("raygeneration" | "miss" | "closesthit" |
  "anyhit")]` (как `.raytrace` Unity). `fire2d_add_assets` / `fire2d_add_raytracing_shader`
  -> Fire2DShaderc -> **`.frt`**: DXIL-библиотека `lib_6_3` (вшитый DXC) + отражение.
  Прагмы: `max_recursion_depth N`, `hitgroup Name closesthit=F anyhit=G` (без них -
  группа `<F>HitGroup` на каждый closest-hit), `raygeneration` / `miss` (порядок),
  `max_payload_size` / `max_attribute_size` (дефолт - из RDAT DXIL), `shader_model 6.5`.
- **Ресурсы space0 - по имени, без register()** (auto-binding DXC + отражение):
  глобальные переменные / cbuffer -> `SetFloat/SetInt/SetVector/SetColor/SetMatrix`;
  `Texture2D` / `RWTexture2D` (RT с `randomWrite`) -> `SetTexture`;
  `StructuredBuffer` / `ByteAddressBuffer` (`BufferUsage::Storage` + `stride`) ->
  `SetBuffer`; `RaytracingAccelerationStructure` -> `SetAccelerationStructure`;
  `SamplerState` - по имени (point/linear/trilinear + clamp/repeat/mirror) или `SetSampler`.
- **Инжект движка (по ссылке на имя)**: EngineConstants (b0 space1: `u_InvViewProj`,
  `u_CameraPos`, `u_Time`; `u_Resolution` = размер запуска), свет (`GetLight` /
  `SampleAmbient` / `Lighting*`, b1 space1), `_RaytracingAccelerationStructure` (t0
  space1), `GenerateCameraRay(pixel, size)`, `HitSurface GetHitSurface(attr)`
  (позиция, нормаль, `faceNormalWS`, `frontFace`, UV, цвет вершин, `baseColor` =
  `_Tint|_Color|_BaseColor` * `_MainTex|_BaseMap` * цвет, `emission`, `metallic`,
  `smoothness`, `specular`, `alphaCutoff`), данные `_RayTracingInstances` /
  `_RayTracingGeometries` / `_RayTracingMaterials` / `_RayTracingBuffers[]` (space2) /
  `_RayTracingTextures[]` (space3). Раскладка - `Graphics/RayTracing/RayTracingSceneLayout.h`.
- **Сцена**: экземпляр TLAS = сабмеш (`InstanceIndex()` -> геометрия + материал, без
  `GeometryIndex()` - работает на DXR 1.0). `RayTracingInstanceSettings`: `mask`
  (`InstanceInclusionMask`: маркеры огней 0x02 не заслоняют теневые лучи 0x01),
  `hitGroupIndex`, `id` (`InstanceID()`), `doubleSided`. `ALPHA_TEST`-материал ->
  не-opaque (any-hit). Лицевая сторона = обход против часовой (как растр, `HitKind()`).
- **Вершины**: `Mesh::GetVertexAttributes()` (`VertexAttributes`: смещения
  позиции/нормали/UV/цвета; `Vertex`/`VertexLit`/`.fmesh`/`Primitives` - сами, свой тип -
  `SetVertexAttributes`). Позиция - `float3` в начале вершины.
- **RHI**: `IsFeatureSupported(DeviceFeature::RayTracing / RayQuery)` (DXR 1.0 / 1.1), `CreateBottomLevelAS` (строится
  сразу), `CreateTopLevelAS` + `BuildTopLevelAS`, `CreateRayTracingPipeline`,
  `DispatchRays(RayTracingDispatchDesc)`; `TextureDesc`/`RenderTargetDesc::randomWrite`,
  `BufferUsage::Storage`. D3D12: `src/RHI/D3D12/D3D12{AccelerationStructure,
  RayTracingPipeline,DeviceRayTracing}`; статические буферы в состоянии чтения +
  NON_PIXEL_SHADER_RESOURCE (вход BLAS, чтение хит-шейдерами).
- **Пока нет**: intersection / callable-шейдеров, локальных корневых аргументов,
  массивов ресурсов в space0, `RWStructuredBuffer`, компактации BLAS, refit BLAS
  (деформация - новый BLAS / `InvalidateMesh`), Vulkan RT.
- Демо `demos/RayTracingDemo` (тени, отражения до 2 отскоков; 1 - трассировка/растр,
  2 - тени, 3 - отражения, 4 - половинное разрешение). Тесты: RenderTests
  `RayTracing/*`, EngineTests `RayTracingAsset`.

## Post-processing - game-level fullscreen эффекты

Стек fullscreen post-эффектов между рендером сцены и present'ом (ping-pong RT,
единый OETF-барьер на present). Headline-кейс: вода, мапящая screen-UV→world.

### Быстрый старт (эффекты добавляй в Scene::OnLoad!)

```cpp
class GameScene : public Scene {
    void OnLoad() override {
        // ... камера, объекты ...
        // ВАЖНО: в OnLoad, НЕ в Application::OnInit - первый swap сцены чистит
        // стек (auto-clear). Эффект из OnInit пропадёт.
        if (auto shader = Assets::LoadShader("fres://Water")) {
            auto mat = std::make_shared<Graphics::Material>(shader);
            mat->SetFloat("_WaterLevel", 1.0f);          // per-frame uniform'ы - через mat
            auto* fx = GetApplication()->AddPostEffect(mat, "water");  // → MaterialEffect*
        }
    }
};
```

`Application`: `PostProcess()` → `PostProcessStack&`; `AddPostEffect(mat, name="")`
→ `MaterialEffect*` (nullptr если mat null); `ClearPostEffects()`. Активные эффекты
ФОРСЯТ scene→RT даже при выключенном linear-пайплайне.

### Пост-шейдер: passthrough VS + screen→world

Пост-шейдеры используют **passthrough clip-space VS** (fullscreen quad движка уже
в NDC, без `u_ViewProj`) И обязаны прокидывать `color` (иначе vertex layout не
совпадёт). Копируй `demos/WaterDemo/PostFx.hlsli` рядом со своим шейдером:

```hlsl
#include "PostFx.hlsli"   // FullscreenVsIn/Out + passthrough vert + PostUvToWorld

float4 frag(FullscreenVsOut i) : SV_TARGET {
    float2 world = PostUvToWorld(i.uv);              // через built-in u_InvViewProj
    if (world.y > waterLevel) return _MainTex.Sample(_MainTex_sampler, i.uv);
    // ... подводный тон/каустика/рефракция (re-sample _MainTex со смещением uv) ...
}
```

### Multi-pass эффекты (bloom и т.п.)

Наследуйся от `Graphics::PostEffect`, переопредели `Render(PostProcessContext& ctx)`:
`ctx.source()` (пред. стадия), `ctx.sceneColor()` (исходная сцена, для композита),
`ctx.AcquireTemp(w,h)` (pooled scratch RT), `ctx.Blit(src, dst, mat)`. Финальный
Blit ОБЯЗАН писать в `ctx.destination()`. `stack.Add(make_shared<MyEffect>())`.

### Occluder mask - исключить помеченные draw'ы из post-эффекта

Headline-проблема: голый fullscreen post-fx (вода: тинт+рефракция) красит ВСЁ
под зоной, включая передний solid-террейн ("вода поверх блоков"). Решение -
per-draw occluder-флаг: помеченные draw'ы пишут occluder-бит в stencil во время
scene->RT прохода (fixed-function, едет на ЛЮБОМ шейдере/vertex-layout'е), движок
резолвит stencil в R8-маску и автоматически биндит её пост-шейдерам как
`_PostFxMask`. WebGL2-safe (stencil сам не сэмплится - материализуется в R8).

```cpp
// 1. Пометить окклюдеры (передний solid-террейн):
sr->excludeFromPostFx = true;          // SpriteRenderer (flush-key в батче)
tileMaterial->SetPostFxOccluder(true); // кастом-меш (Mesh+Material, любой шейдер)
// Low-level (сырой draw мимо Material/Mesh): после своего BindPipeline -
//   device.SetStencilState(Graphics::OccluderStencilWrite()); draw;
//   device.SetStencilState(Graphics::StencilDisabled());

// 2. В пост-шейдере объявить свойство + early-out (движок биндит маску сам):
//   properties { _PostFxMask ("PostFx Mask", 2D) = "black" }
//   if (_PostFxMask.Sample(_PostFxMask_sampler, i.uv).r > 0.5)
//       return _MainTex.Sample(_MainTex_sampler, i.uv);   // помеченное - сцена как есть
//   ... иначе применить эффект ...
```

- **Дефолт "black" = эффект везде**: маски нет (нет окклюдеров / не-GL backend /
  сбой RT) → `_PostFxMask` чёрная → эффект применяется ко всему (pre-feature
  поведение). Шейдеры без `_PostFxMask` не затрагиваются (bind по имени - no-op).
- **Whole-quad по умолчанию** (без alpha-теста, fixed-function) - дёшево и shader-
  agnostic; для непрозрачных/прямоугольных окклюдеров. У спрайта с прозрачными
  краями был бы прямоугольный ореол - для этого есть **per-pixel toggle**:
  - `SpriteRenderer::occluderAlphaTest = true` (opt-in): occluder-спрайт рисуется
    ALPHA_TEST-вариантом built-in Sprite-шейдера (discard при alpha<0.5) - discard'-
    нутые фрагменты не пишут stencil → маска по форме спрайта. Цена: цвет окклюдера
    тоже alpha-tested (жёсткие края) - норм для cutout-террейна. (С кастомным
    `sr->material` флаг игнор - см. ниже.)
  - **Кастомный шейдер/меш-окклюдер**: per-pixel БЕСПЛАТНО - просто `discard`
    прозрачные фрагменты в своём шейдере (отброшенный фрагмент не доходит до записи
    stencil). Движку ничего делать не надо; так же для кастом-cutoff (свой _Cutoff).
- Маска R8, делит depth/stencil RB scene-RT (`CreateRenderTargetSharingDepthStencil`).
  sceneRT получает stencil только когда post активен; резолв безусловный (один
  дешёвый R8-квад). Бит 0 stencil зарезервирован (`Graphics::kPostFxOccluderBit`).
- Файлы: `Graphics/OccluderStencil.{h,cpp}`, `Graphics/PostProcess/PostFxMask.{h,cpp}`,
  built-in `shaders/MaskResolve.shader`. Демо: `demos/WaterDemo` (передние блоки -
  спрайт + кастом-меш + круг-cutout окклюдеры; **M** - A/B "вода поверх блоков", **N**
  - per-pixel vs whole-quad на круге). **ABI не менялся** (`_PostFxMask` - property).

### Цвет / порядок / детали

- Интермедиаты держат **linear** цвет: RGBA16F под linear-пайплайном (нет per-stage
  banding), RGBA8_SRGB fallback если backend не умеет float-RT (probe в Initialize,
  лог `floatRT=yes/no`), RGBA8 (gamma) под non-linear. OETF - РОВНО на present.
- Порядок = порядок `Add` (reorder: `MoveBefore/MoveAfter/ToFront/ToBack` по
  `PostEffect*`). `SetEnabled(false)` исключает из цепочки. `Find(name)` для дебага.
- Файлы: `Graphics/PostProcess/{PostEffect,MaterialEffect,PostProcessContext,
  PostProcessStack,PostBlitter}`. Демо: `demos/WaterDemo` (headline), `demos/PostFxDemo`
  (WAVE/GRAYSCALE/VIGNETTE через стек).
- **NB shader ABI v12**: `u_Model` (per-draw MODEL, Unity UNITY_MATRIX_M) добавлен
  в EngineConstants (offset 400, 400->464 б) - MeshRenderer уважает transform
  объекта; batched sprite/line пишут identity. Built-in `Mesh`-шейдер
  (`mul(u_ViewProj, mul(u_Model, pos))`); Standard (instancing) не тронут. Все
  `.fgs` регенерятся in-tree; downstream `.fres` - перекукить (engine-driven,
  game-код не меняется). `kShaderBinaryVersion` 11->12.
- **NB shader ABI v11** (унификация Vertex2D/Vertex3D -> единый Vertex):
  EngineConstants НЕ менялся (400 б). MaskResolve/LinearPresent мигрированы
  `float2`->`float3 a_Pos` (vertex-layout reflection этих `.fgs`: stride 32->36);
  только SDF_Text остался `float2` (отдельный VertexSDFText с `weight`).
  `kShaderBinaryVersion` 10->11.
  - **Downstream C++ миграция (HARD BREAK, без compat-алиасов)**: потребители
    (напр. BuddyPathOfThreats) при бампе submodule'а правят исходники:
    `Camera2D`->`BaseCamera`, `Vertex2D`/`Vertex3D`->`Vertex`,
    `StandardVertex{2D,3D}Layout`->`StandardVertexLayout`, `Quad3D`->`Quad`,
    `Cube3D`->`Cube`, а 2-компонентные vertex-позиции `{x,y}` -> `{x,y,0}`
    (Vertex.position = Vec3). Это громкая ошибка КОМПИЛЯЦИИ (не тихий мусор) +
    перекук `.fres`.
- **v10** (Phase 1 Unity-like 3D pipeline): EngineConstants расширен 352->400 байт
  (`u_CameraForward`/`u_CameraUp`/`u_NearFarFovAspect`). Built-in Sprite/Line -
  `float3 a_Pos : POSITION`. v9 (`u_InvViewProj`) и v8 baseline здесь же. In-tree
  rebuild регенерит все `.fgs`; downstream `.fres` бандлы - перекукить.

---

## Volume-система - вид кадра по зонам (Unity HDRP/URP Volume framework)

Как в Unity: вид кадра (AO, туман, bloom, тонмаппер, цветокоррекция, свои эффекты)
задают **объёмы** сцены, а не камера. Объём (`Volume`) держит **профиль**
(`Graphics::VolumeProfile`) - набор **override'ов** (`Graphics::VolumeComponent`, у
каждого параметры `VolumeParameter<T>`). Экранная камера каждый кадр смешивает объёмы
по своей позиции в свой **стек** (`cam->volumeStack`), эффекты движка читают значения
оттуда. Глобальный объём - вид всей сцены; локальный (коробка / шар) - зона, к которой
кадр плавно переходит, когда камера входит (переулок в тумане, пещера без bloom).

```cpp
// Вид всей сцены (Scene::OnLoad):
auto* global = Volume::CreateGlobal(*this);            // новый объект + профиль
auto& profile = *global->profile;
profile.Add<Graphics::Tonemapping>().mode.Override(Graphics::TonemappingMode::AgX);
auto& bloom = profile.Add<Graphics::Bloom>();
bloom.intensity.Override(0.8f);                        // Override = значение + overrideState
auto& ao = profile.Add<Graphics::AmbientOcclusion>();
ao.intensity.Override(1.0f);
auto& fog = profile.Add<Graphics::VolumetricFog>();
fog.enabled.Override(true);
fog.density.Override(0.15f);

// Зона: переулок гуще в тумане, 2 м плавного перехода у границы.
auto* alley = Volume::CreateBox(*this, { 12, 2, -30 }, { 6, 6, 20 }, /*blendDistance*/ 2.0f);
alley->priority = 1;                                   // поверх глобального
alley->profile->Add<Graphics::VolumetricFog>().density.Override(0.5f);   // остальное - из глобального

// Общий профиль у нескольких объёмов (shared_ptr - правка видна всем):
auto rainy = std::make_shared<Graphics::VolumeProfile>();
Volume::CreateBox(*this, posA, sizeA, 1.0f, rainy);
Volume::CreateBox(*this, posB, sizeB, 1.0f, rainy);

// Чтение смешанных значений (кадр экранной камеры):
const auto& f = cam->volumeStack.Get<Graphics::VolumetricFog>();
if (f.IsActive()) { float d = f.density.value; }
```
- **`Volume`** (`Scene/Volume.h`, компонент): `profile` (Unity sharedProfile, null - ничего
  не задаёт), `isGlobal` (дефолт true), `priority` (выше - накладывается позже, поверх),
  `weight` (0..1), `blendDistance` (м за границей формы: вес гаснет `1 - d / blendDistance`;
  0 - снаружи не действует), `layer` (рендер-слой: камера смешивает объёмы своих
  `volumeLayerMask`), форма локального - `shape` (`VolumeShape::Box` - `center` + `size`
  полный, `Sphere` - `center` + `radius`), в пространстве объекта: поворот и масштаб
  учитываются (шар - наибольший масштаб). `DistanceTo(p)`, `WeightAt(p)`, `SetEnabled`;
  фабрики `CreateGlobal(scene, profile = null)`, `CreateBox(scene, position, size,
  blendDistance = 0, profile = null)` (null - новый пустой профиль). Регистрация - как у
  Light (`Scene::VolumeMgr()`): выключенный / на неактивном объекте - не участвует.
- **Смешивание** (`VolumeManager::Evaluate(stack, position, layerMask)` - Unity
  VolumeManager.Update): стек к значениям по умолчанию, затем объёмы с профилем по
  возрастанию `priority` (равные - в порядке регистрации), каждый с весом `WeightAt`:
  параметры с `overrideState` идут к значению профиля (`VolumeStack::Apply`). Параметр,
  который верхний объём не задал, остаётся от нижних - локальному достаточно задать то,
  чем зона отличается. `RenderPipeline` зовёт его перед кадром экранной камеры (позиция
  камеры); игра может - для своей точки (зона под игроком, звук).
- **Интерполяция** (`VolumeInterpolate`, Unity `VolumeParameter.Interp`): float, `Vec2/3/4`,
  `Color`, `HDRColor` - линейно; целые - с отбрасыванием дробной части; bool, enum и прочее
  - ступенькой (любой ненулевой вес берёт значение объёма). Свой тип параметра - перегрузка
  `VolumeInterpolate(const T&, const T&, float)` в его пространстве имён.
- **Override'ы движка** (значения по умолчанию ничего не включают):

  | Override | Файл | Включён, когда | Что |
  |---|---|---|---|
  | `AmbientOcclusion` | `Graphics/AmbientOcclusion.h` | `intensity > 0` | экранный AO (см. "Экранный AO") |
  | `VolumetricFog` | `Graphics/PostProcess/VolumetricFog.h` | `enabled` (HDRP Fog.enabled) | объёмный туман |
  | `Bloom` | `Graphics/PostProcess/Bloom.h` | `intensity > 0` | ореол HDR-кадра |
  | `Tonemapping` | `Graphics/PostProcess/Tonemapping.h` | `mode != None` | тонмаппер |
  | `ColorAdjustments` | `Graphics/PostProcess/ColorAdjustments.h` | что-то не по умолчанию | экспозиция, контраст, фильтр, насыщенность |

- **Профиль**: `Add<T>(overrides = false)` (уже есть - тот же), `Get<T>()` (null - нет),
  `Has<T>()`, `Remove<T>()`, `Components()`. **Override**: `active` (галочка в профиле:
  false - как будто его нет; так демо выключают эффект клавишей), `Parameters()`,
  `SetAllOverridesTo(bool)`, `AnyOverride()`. **Параметр**: `value`, `overrideState`,
  `Override(v)`. **Стек**: `Get<T>()` (нет ни одного объёма - значения по умолчанию),
  `Reset()`, `Apply(profile, weight)`; копируется (камера - value-тип).
- **Камера**: `volumeLayerMask` (Unity Camera.volumeLayerMask), `volumeStack`. Объёмы
  смешивает только экранная камера; target-камеры (`targetTexture`: отражения, мини-карта)
  - без AO, тумана и финальной обработки, как и раньше.
- **Свой override + свой пост-эффект** (Unity custom post-processing):
  ```cpp
  class Vignette final : public Graphics::VolumeComponent {
  public:
      Graphics::VolumeParameter<float> intensity { this, 0.0f };   // this - владелец: параметр регистрируется сам
      Graphics::VolumeParameter<Color> color     { this, Color::Black() };
      bool IsActive() const { return intensity.value > 0.0f; }
  };
  class VignetteEffect : public Graphics::PostEffect {
      bool IsActive(const Graphics::VolumeStack& v) const override {
          return m_Enabled && v.Get<Vignette>().IsActive();   // нет объёма - эффект не занимает проход
      }
      void Render(Graphics::PostProcessContext& ctx) override {
          const Vignette& s = ctx.volumes().Get<Vignette>();
          m_Mat->SetFloat("_Intensity", s.intensity.value);
          ctx.BlitThrough(*m_Mat);
      }
  };
  app->PostProcess().Add(std::make_shared<VignetteEffect>());
  profile.Add<Vignette>().intensity.Override(0.4f);
  ```
- **Порядок кадра**: смешивание объёмов -> AO (до opaque) -> сцена -> туман (эффект движка
  первым в цепочке стека, `VolumetricFogRenderer`) -> эффекты `PostProcessStack` -> блики
  -> bloom -> вывод кадра (экспозиция, цвет, тонмаппер). Туман включает снимок глубины
  кадра сам (`depthTextureMode` для него не нужен).
- Позиция для локальных объёмов - позиция камеры (Unity volumeTrigger - пока нет).
- Тесты: EngineTests `Volume` (интерполяция по типам, профиль, стек: Apply / Reset / копия,
  priority и вес, параметр от нижнего объёма, слои, выключенный / неактивный / уничтоженный
  объём, коробка с поворотом и масштабом, шар, blendDistance, глобальный под локальным,
  активность override'ов движка), RenderTests `AmbientOcclusion` / `VolumetricFog` / `HDR`
  (через объёмы).
- **HARD BREAK (2026-11)**: настройки вида кадра ушли с камеры в объёмы.
  `cam->ambientOcclusion` (`AmbientOcclusionSettings`) -> override `AmbientOcclusion`
  (`enabled = true` -> `intensity.Override(x)`, intensity по умолчанию 0);
  `cam->postProcessing` (`CameraPostProcessing`) -> `Tonemapping` (`tonemapping` -> `mode`),
  `ColorAdjustments` (`postExposure` / `contrast` / `saturation` / `colorFilter`), `Bloom`
  (`bloom.*`); туман `std::make_shared<VolumetricFog>()` + `fog->settings` +
  `PostProcess().Add(fog)` -> override `VolumetricFog` (`enabled.Override(true)` + параметры),
  эффект переименован в `VolumetricFogRenderer` (держит Application), `VolumetricFogSettings`
  удалён. `PostEffect::IsActive()` -> `IsActive(const VolumeStack&)`,
  `PostProcessStack::HasActiveEffects()` / `ActiveCount()` / `Execute(...)` принимают стек
  объёмов; `PostProcessResult::grading` -> `volumes`; `GradeColor` / `ApplyFinalGrading` -
  от стека, `IsFinalGradingActive(stack)`. Ошибки - громкие (компиляция).

## HDR, тонмаппинг, bloom - финальная обработка кадра камеры

HDR-кадр + финальная обработка (Unity URP: `Camera.allowHDR` + override'ы объёма Bloom /
Color Adjustments / Tonemapping - см. "Volume-система"). Нужен linear-пайплайн
(`ColorPipeline::SetLinearEnabled`).

```cpp
cam->allowHDR = true;                                   // сцена в RGBA16F: яркость > 1 не обрезается
profile.Add<Graphics::Tonemapping>().mode.Override(Graphics::TonemappingMode::AgX);   // None (дефолт) | Neutral | ACES | AgX
auto& adj = profile.Add<Graphics::ColorAdjustments>();
adj.postExposure.Override(0.5f);                        // EV
adj.contrast.Override(10.0f);                           // -100..100, вокруг серого 18%
adj.saturation.Override(-10.0f);                        // -100..100 (-100 - ч/б)
adj.colorFilter.Override(HDRColor(Color::Hex(0xFFF0E0)));   // умножает кадр
auto& bloom = profile.Add<Graphics::Bloom>();
bloom.intensity.Override(0.8f);                         // 0 - выкл. (дефолт)
bloom.threshold.Override(1.0f);  bloom.thresholdKnee.Override(0.5f);
bloom.scatter.Override(0.7f);    bloom.tint.Override(HDRColor(Color::White()));
bloom.clamp.Override(65472.0f);  bloom.maxIterations.Override(6);

mat->SetColor("_EmissionColor", HDRColor(Color::Hex(0x66CCFF), 2.0f));   // эмиссия x4 - светится
```
- **Порядок** (как Unity URP): сцена -> `PostProcessStack` (свои эффекты, видят HDR-значения)
  -> bloom (`Graphics::BloomRenderer`, свой шейдер) -> LUT цветокоррекции
  (`Graphics::ColorGradingLutRenderer`, шейдер `ColorGradingLut` - аналог URP LutBuilderHdr:
  цветовой фильтр -> контраст -> насыщенность -> тонмаппер запекаются в таблицу 32^3,
  перерисовка только при смене настроек) -> финальный проход `FinalPost` (аналог URP
  UberPost + FinalPost одним проходом): экспозиция -> + bloom * tint -> выборка из LUT ->
  sRGB. Эффекты в `FinalPost` не живут: он применяет готовые текстуры, части включают
  keyword'ы `_COLOR_GRADING` / `_BLOOM` / `_SHARP_UPSCALE` / `_LINEAR_TO_SRGB` (без них -
  копия бит в бит). Новый override цвета (баланс белого, кривые) добавляется только в
  `ColorGradingLut`. Дефолты ничего не меняют (`IsFinalGradingActive(stack)`,
  `IsColorGradingActive(stack)` - нужна ли LUT).
- **LUT**: 2D-полоса 1024 x 32 (срезы синего по X), RGBA16F (без float-целей - RGBA8_SRGB);
  вход - ARRI LogC (как Unity), сдвинутый так, что чёрный - ровно узел 0 (иначе LogC(0)
  между узлами поднимал бы чёрный до ~2/255); узлы покрывают linear 0..~59. Против
  формул - до ±3 уровней из 255 (тесты, включая тёмные тона).
- **Тонмапперы**: `Neutral` - Khronos PBR Neutral (цвета до ~0.76 как есть, выше -
  сжатие к 1; хорош для стилизации/toon), `ACES` - RRT+ODT (аппроксимация Hill;
  контрастный "киношный"), `AgX` - Sobotka/Blender 4 (мягкий уход ярких цветов в белый).
  `None` - всё выше 1 обрезается (как без HDR).
- **Bloom**: половина разрешения - первое уменьшение с обрезкой вспышек (`clamp`), средним
  Карис (одиночный яркий пиксель не мигает) и мягким порогом (`threshold`/`thresholdKnee`)
  -> уменьшения вдвое 13 выборками (Jimenez) -> обратная сборка тентом 3x3 с
  `lerp(крупный, мелкий, scatter)`. RGBA16F; без `DeviceFeature::ColorRenderableFloat` -
  выкл. (warn-once). Цепочка RT - `Application::m_Bloom`.
- **HDR-кадр**: `allowHDR` + linear + float-цели -> scene RT `RGBA16F` (иначе прежний
  `RGBA8_SRGB`). Пока - у экранной (главной) камеры; target-камеры (`targetTexture`) без
  HDR и без обработки.
- **CPU-эталон**: `Graphics::Tonemap(mode, linear)`, `Graphics::GradeColor(volumeStack, linear,
  bloom)` - та же математика, что LUT + FinalPost без огрубления таблицы (превью, тесты);
  `Graphics::ApplyFinalGrading(mat, &volumeStack, bloomTex, lutTex)` - keyword'ы и параметры в
  материал `FinalPost`; `BloomRenderer` берёт `BloomSettings` (`Bloom::Settings()`).
- **`PostProcessResult`** несёт `volumes` (стек объёмов экранной камеры) + `bloom` + `lut` до
  `IRenderHost::PresentFrame`; получил конструктор `(texture, isLinear)`.
- **HARD BREAK (2026-11)**: `BuiltinShaders::LinearPresent()` -> `FinalPost()` (keyword'ы вместо
  uniform'ов `_ApplyOETF` / `_Grade` / `_GradeParams` / `_ColorFilter`) и `Blit()` (копия);
  `ApplyFinalGrading(mat, volumes, bloom)` -> `(mat, volumes, bloom, lut)`.
- Тесты: RenderTests `HDR` (GL + D3D12: вывод кадра = CPU-эталон для None/Neutral/ACES/AgX и
  цветокоррекции в ярких и тёмных тонах, чёрный остаётся чёрным, без keyword'ов - копия,
  bloom даёт затухающий ореол), EngineTests
  `HDR` (HDRColor, тонмапперы, цветокоррекция). Демо: `demos/ModelDemo` (HDR + ACES + bloom,
  маркеры огней +2 стопа; 6 - вкл/выкл).

## Объёмный туман - VolumetricFog (стелющийся туман, лучи прожекторов)

Override объёма (Unity HDRP Fog + Volumetric Fog, см. "Volume-система"); рисует
`VolumetricFogRenderer` экранной камеры первым эффектом пост-обработки (HDR-кадр, до
bloom), как Frostbite: туман у земли с волнистым верхом и клубами шума, его несёт ветер;
свет всех источников кадра рассеивается в нём (конусы spot - видимые лучи, огни - ореолы,
солнце - с тенями), ambient сцены даёт цвет дымки вдали. Локальный объём делает зону
гуще / реже с плавным переходом.

```cpp
auto& f = profile.Add<Graphics::VolumetricFog>();
f.enabled.Override(true);                // false (дефолт) - тумана нет
f.density.Override(0.2f);                // ослабление у земли, 1/м
f.globalDensity.Override(0.005f);        // дымка на любой высоте (дальние дома - в марево)
f.baseHeight.Override(0.0f);  f.heightFalloff.Override(1.2f);   // слой: плотность падает в e раз на 1.2 м выше
f.heightNoise.Override(1.0f);            // волны верха слоя, м
f.noiseScale.Override(0.3f);  f.noiseIntensity.Override(1.0f);  // клубы (1/м) и их рваность
f.wind.Override({ 0.4f, 0.05f, 0.6f });  // м/с
f.anisotropy.Override(0.6f);             // Хеньи-Гринстейн g: ярче, когда свет навстречу
f.lightIntensity.Override(1.0f);  f.ambientIntensity.Override(0.7f);
f.sceneScatter.Override(1.0f);           // ореол ярких мест в дымке (неон, окна)
f.sceneScatterThreshold.Override(1.0f);  f.sceneScatterSpread.Override(0.85f);   // с какой яркости и как широко
f.maxDistance.Override(350.0f);  f.steps.Override(48);  f.resolutionScale.Override(0.5f);
light->volumetricIntensity = 0.0f;       // этот свет туман не рассеивает (HDRP volumetricDimmer)
```
Глубину кадра туман включает сам (`depthTextureMode` не нужен).
- **Марш** (resolutionScale разрешения): луч от камеры до глубины сцены (небо - до
  maxDistance), выборки квадратично чаще у камеры, начало сдвинуто шумом по пикселю;
  в точке - плотность и свет: ambient + `GetLight` всех источников (до 16, свет главной
  камеры; тени - карта теней кадра) * фаза Хеньи-Гринстейна * `Light.volumetric`.
  **Отрезок источника**: раз на пиксель для каждого источника - участок луча, где он
  может светить (сфера range, у spot - ещё его конус, аналитически: конус выпуклый -
  один отрезок). Источник считается только на шагах, перекрывающих свой отрезок, в
  точке внутри перекрытия с весом его доли шага: узкий луч прожектора вдали (уже шага)
  не проскакивает между выборками и почти ничего не стоит пикселям мимо него.
  Цена - в источниках, чьи отрезки длинные: широкая заливка в тумане стоит как солнце
  (в шоукейсе 4 заливки с `volumetricIntensity` 0.05-0.12 стоили ~4.5 мс в 4K -
  выключены в тумане, сцену красят).
  Интегрирование как у Frostbite (рассеяние внутри шага с учётом ослабления) -
  точное для постоянной плотности. Результат - RGBA16F: rgb - рассеянный свет, a -
  пропускание.
- **Ореол ярких мест**: своя цепочка bloom (`BloomRenderer`: мягкий порог
  `sceneScatterThreshold`, уменьшения, сборка с разбросом `sceneScatterSpread`) - вклад
  `sceneScatter * (1 - T)`. Только яркое (неон, окна): раньше бралась копия всего кадра
  в 1/8 - сквозь туман мылила дальний план (буквы, переплёты), особенно на узком угле
  камеры.
- **Сборка**: повышение разрешения по 16 соседям с весом по близости глубины (край
  предмета не берёт туман фона), `кадр * T + рассеяние + свечение`.
- `Light::volumetricIntensity` (дефолт 1) - множитель света в тумане; в шейдерах -
  поле `Light.volumetric` (`u_LightColor[i].w`, layout `LightConstants` не менялся).
  Заполняющий свет "для лица" с 0 - иначе светил бы вдоль улицы в камеру.
- Без `ColorRenderableFloat` - кадр копируется как есть (warn-once).
- Тесты: RenderTests `VolumetricFog` (GL + D3D12, через объём сцены: однородный туман =
  `E*T + A*(1-T)` на 3 и 12 м; spot поперёк взгляда светит своим конусом;
  volumetricIntensity = 0 убирает его из тумана; выключенный override - рендерер неактивен). Шейдер - built-in `VolumetricFog.shader` (`BuiltinShaders::VolumetricFog()`).

## Блики в объективе - LensFlare (прожектор в камеру, солнце)

Unity SRP Lens Flare: компонент на источнике + набор элементов; рисует
`Graphics::LensFlareRenderer` экранной камеры после стека пост-обработки (туман на
блик не ложится - он в объективе) и до bloom (яркое ядро даёт ореол).

```cpp
auto* flare = spotGo->AddComponent<LensFlare>();      // на объекте со spot-Light
flare->intensity = 1.0f;                              // data - LensFlareData::Spotlight()
flare->tint      = Color::Hex(0xF4F6FFFF);
flare->occlusionRadius = 0.08f;                       // м: диск проверки закрытости
// flare->data = myData;  flare->scale; flare->offset; flare->maxDistance (250 м)
// flare->attenuationByLightShape (spot - только в конусе), flare->useOcclusion

auto data = std::make_shared<Graphics::LensFlareData>();
Graphics::LensFlareElement e;
e.shape    = Graphics::LensFlareShape::Polygon;       // Glow | Ring | Polygon | Streak | Starburst
e.position = 1.4f;                                    // ось источник -> центр кадра: 0 / 1 / 2 - зеркально
e.size     = 0.06f;  e.sides = 6;  e.chromatic = 0.05f;
e.color    = HDRColor(Color::Hex(0x9AFFB8), -4.0f);
data->elements.push_back(e);
```
- **Элементы** процедурные (без текстур): `Glow` (ядро, засветка, вуаль), `Ring` (гало),
  `Polygon` (призрак диафрагмы, `sides`, `chromatic` - радужная кромка), `Streak`
  (анаморфная полоса, `aspect` - десятки), `Starburst` (лучи разной длины, `rays`).
  `rotation`, `alignToAxis`, `softness`, `ringWidth`. Размер - доля высоты кадра.
- **Spot** с `attenuationByLightShape` бликует, только когда камера в его конусе (ярче к
  оси) - качающийся прожектор "слепит", проходя лучом по объективу; `Directional` -
  источник бесконечно далеко против forward; дальше `maxDistance` гаснет.
- **Закрытость** - в вершинном шейдере: 12 точек диска вокруг источника против
  `_CameraDepthTexture` (нужен `depthTextureMode = Depth`; без глубины - виден),
  глубина источника сдвинута к камере на радиус (корпус лампы не закрывает свой блик).
  У края кадра гаснет; за кадром и за спиной - не рисуется.
- Кадр с бликами - копия HDR-кадра + элементы сложением (одна полноэкранная копия,
  только когда блики есть). `LensFlareData::Spotlight()` - готовый набор.
- Тесты: RenderTests `LensFlare` (GL + D3D12: ядро на проекции источника, закрытый
  преградой - нет, за кадром / за спиной - кадр не тронут, spot - только в конусе, 6000
  отрисовок одним набором текстур - все дошли).

## Плоское отражение - PlanarReflection (зеркала, мокрый пол, лужи, вода)

Камера-двойник под плоскостью объекта рисует сцену в текстуру, материал объекта
сэмплит её по экранным UV (как HDRP Planar Reflection Probe).

```cpp
auto* floorGo = Instantiate<GameObject>();                 // плоскость - позиция + transform.up()
floorGo->AddComponent<MeshRenderer>()->material = wetFloor;  // шейдер объявляет _ReflectionTex
auto* refl = floorGo->AddComponent<PlanarReflection>();
refl->resolutionScale = 0.5f;            // доля разрешения главной камеры
refl->clipPlaneOffset = 0.005f;          // отсечение чуть выше зеркала
refl->cullingMask     = ~RenderLayerMask::GetMask({ "UI" });
refl->hdr             = true;            // RGBA16F: неон в отражении тоже даёт bloom
refl->blurLevels      = 5;               // пирамида _ReflectionTex1..5 (каждый уровень вдвое меньше, размыт)
refl->depthTexture    = true;            // _ReflectionTexDepth + InvVP0..3 / Plane / Params - contact hardening
```
```hlsl
// В шейдере пола (clip - SV_POSITION из VS, прокинутый варьингом):
float2 suv  = ScreenToTargetUV(ClipToScreenUV(i.clip));          // + искажение рябью
float3 refl = _ReflectionTex.Sample(_ReflectionTex_sampler, suv).rgb;
```
- Двойник: вид = вид главной камеры * `Mat4::Reflection(plane)`, позиция - отражённая
  (`u_CameraPos`, сортировка, затухание огней), проекция - косая
  (`CalculateObliqueMatrix`): всё ниже зеркала (и сам пол) отсекается проекцией.
  Поза - в `Camera::onPreRender` (перед своей отрисовкой - без отставания от главной).
  Дочерний объект: уничтожается и выключается вместе с отражающим.
- Текстура задаётся как `textureName` материалам рендереров объекта, у шейдера которых
  есть такой sampler; `Texture()` / `ReflectionCamera()` / `BlurTexture(level)` - для своих нужд.
- **Глянцевое отражение** (мокрый асфальт, шероховатый металл): `blurLevels` (0..6) -
  пирамида `<textureName>1..N`, строится в `Camera::onPostRender` двойника (Unity
  OnPostRender: зовёт `RenderPipeline` после отрисовки target-камеры) уменьшением Bloom
  (13 выборок); шейдер выбирает уровень по шероховатости (`SampleLevel`, ручная
  интерполяция уровней). `depthTexture` - глубина двойника `<textureName>Depth` +
  `<textureName>InvVP0..3` (столбцы обратной ViewProjection двойника), `<textureName>Plane`
  (n, d мира), `<textureName>Params` (x - глубина NDC [0,1] у бэкенда, y - уровней, zw -
  размер текстуры): `ndc = (screenUV * 2 - 1, x ? d : d * 2 - 1)` -> `Q = InvVP * ndc` -
  настоящая точка отражённого предмета, `L = |Q - P|` - расстояние по лучу: искажение
  рябью (луч возмущённой нормалью проходит L и проецируется главной камерой) и размытие
  растущее с L (чётко у точки касания, мягко вдали). Пример - шейдер WetStreet шоукейса.
- **Камера**: `worldToCameraOverride` (Unity `worldToCameraMatrix`), `CalculateObliqueMatrix(
  clipPlaneCameraSpace)` (Unity; метод Lengyel'а, NDC-конвенция бэкенда), `BaseProjection()`,
  `IsMirrored()` (det вида < 0); `Mat4::Reflection(plane)`; `Camera::onPreRender` (Unity
  OnPreRender - зовёт `RenderPipeline` перед target-камерой, главная - экранная),
  `Camera::onPostRender` (после отрисовки в `targetTexture`, до сэмплинга - пирамида, размытие).
- **RHI** `IRenderDevice::SetInvertCulling(bool)` (Unity `GL.invertCulling`): зеркальная камера
  переворачивает обход граней; `RenderPipeline` включает его сам для камеры с `IsMirrored()`.
  GL - `glFrontFace`, D3D12 - `FrontCounterClockwise` в ключе PSO.
- Тесты: EngineTests `ReflectionMath` (отражение, косая проекция: пол на ближней плоскости,
  под ним - отсечено), RenderTests `PlanarReflection` (GL + D3D12: куб над полом - там, куда
  проецирует двойник; куб под полом - отсечён; глубина и уровни пирамиды вдвое меньше,
  размытый куб на месте).

## RenderTexture - off-screen рендеринг (Unity-inspired)

`Graphics::RenderTexture` - обёртка над RHI render target'ом, которую можно
сэмплить как обычную `Texture` (`AsTexture()`), рендерить в неё камеру
(`Camera::targetTexture`), читать на CPU (`ReadPixels`/`SavePNG`) и гонять через
`Graphics::Blit` для цепочек эффектов. Это РУЧНОЙ путь (зеркала / мини-карта /
порталы / 3D-в-UI / скриншоты); авто scene-color-grab (`_SceneColor`/рефракция)
- отдельный движковый путь, не затронут.

```cpp
// Создание. CreateForCamera => RT с depth (для камеры обязателен - иначе
// opaque z-test молча no-op). Create(...) - общий, опции hasDepth/MSAA/format.
auto rt = Graphics::RenderTexture::CreateForCamera(256, 256);

// Сэмпл где угодно где принимается Texture (Material / SpriteRenderer / UI Image):
img->texture = rt->AsTexture();        // живой color attachment, обновляется каждый кадр

// Камера -> RT (Unity Camera.targetTexture). Камера НЕ должна быть MakeMain -
// движок рисует target-камеры в начале кадра (Render::RenderPipeline), до
// основного прохода, тем же Scene::Render. shared_ptr: камера со-владеет RT.
auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(28.0f);   // не CreateOrthographic: та делает главной
cam->targetTexture    = rt;
// Unity Camera.clearFlags + backgroundColor (единая политика screen+target):
//   SolidColor (дефолт) - clear color+depth в backgroundColor
//   Depth / Nothing     - только depth / ничего (камера-стэкинг, accumulation)
//   Skybox              - hook есть, реализация позже
cam->clearFlags       = Graphics::CameraClearFlags::SolidColor;
cam->backgroundColor  = { 0, 0, 0, 1 };   // прозрачный композит-RT: a=0 при SolidColor
cam->cullingMask      = ~RenderLayerMask::GetMask({ "UI" });  // напр. минимап без UI
// projectionOverride (Unity Camera.projectionMatrix) - для planar-зеркал/порталов:
//   cam->projectionOverride = ObliqueNearPlane(...);

// CPU readback (RGBA8 top-down). Main-thread/GL-context; НЕ во время render-pass'а.
Graphics::PixelReadback px = rt->ReadPixels();   // px.pixels / px.width / px.ToTexture()
rt->SavePNG("shot.png");                          // ReadPixels -> IO::EncodePng -> файл
// float-RT (RGBA16F/32F) readback -> ok=false (glReadPixels на float-FBO не гарантирован).

// Скриншот ПРЕЗЕНТОВАННОГО кадра (со всем post-fx) - движок сам НЕ делает,
// проект вызывает (свой хоткей). One-shot deferred callback (конец кадра):
app->CaptureBackbuffer([](const Graphics::PixelReadback& r){ /* IO::EncodePng + write */ });

// Graphics::Blit - цепочки эффектов вне PostProcessStack (caller владеет RT,
// нет pool'а, нет global active-RT):
Graphics::Blit(srcTex, dstRT);             // passthrough-копия
Graphics::Blit(srcTex, dstRT, effectMat);  // mat сэмплит _MainTex (passthrough clip-VS)
Graphics::Blit(srcRT, dstRT);              // RT->RT сахар; src==dst => no-op + warn
```

**Ориентация:** RT сэмплится правильной стороной вверх БЕЗ спецобработки - RT
рендерится в native-ориентации backend'а (GL world-top → texture v=1), ровно как
uploaded-текстура после flip-on-upload. (Пинится RenderTests
`RenderTextureOrientation`.)

**Захваты между opaque и transparent** (`_SceneColor`, `_CameraDepthTexture`) - только у
экранной камеры: `RenderTargetCameras` снимает колбэк `m_OnAfterOpaque` (раньше колбэк
прошлого кадра срабатывал в проходе target-камеры при `depthTextureMode`/рефракции и уводил
её прозрачное в кадр экрана - текстура камеры оставалась без текста/спрайтов).

**Лимиты v1** (документированы): target-камера рендерит **ВСЮ** сцену (нет
`cullingMask` - у движка пока нет layer-системы; зеркало-спрайт видимое своей
камере даёт 1-кадровый feedback, не UB); target-камеры **без** post-fx / scene-
color-grab; multi-target порядок = instantiate (portals-of-portals = 1-кадровый
лаг); нет temp-RT pool (caller сам аллоцирует ping-pong RT, как Unity
`Graphics.Blit`), нет RT-мипов, нет async readback. **Shader ABI не менялся**
(RT - обычный texture bind). Демо: `demos/RenderTextureDemo` (мини-карта камеры
в UI Image + M/P скриншоты).

---

## Audio - miniaudio + TinySoundFont (SF2 synth)

Движок звука построен на single-header библиотеках:
- **miniaudio** - audio device (WASAPI/WebAudio/ALSA/CoreAudio), декодеры MP3/WAV/FLAC
  (+ OGG через stb_vorbis) - для исходников без запекания
- **QOA** + **stb_vorbis** (`Fire2DSoundCodec`) - кодеки запечённого `.fsnd`
- **TinySoundFont (tsf.h)** + **TinyMidiLoader (tml.h)** - SF2/SF3 synth + MIDI parser

Звук-ассеты пекутся в `.fsnd` (см. "Asset bundles → .fsnd"): кодек, способ
загрузки, петля, частота решаются при сборке, рантайм только читает.

Цель - **маленький размер билда**: вместо MP3/OGG файлов (мегабайты), игра грузит SF2 soundbank (1-5 МБ один на всю игру) + MIDI-треки (десятки КБ на трек).

### API

```cpp
// Процедурный beep - никакие файлы не нужны (для UI-кликов и отладки)
auto beep = AudioClip::MakeSineBeep(440.0f /*Hz*/, 0.2f /*sec*/);
Audio::PlayOneShot(beep);

// Запечённый .fsnd (URI без расширения) либо исходник с диска (dev). Через
// AssetManager::ReadAssetBytes - fres://-URI и disk fallback; кэш по path.
auto laser = Assets::LoadAudioClip("fres://Sfx/Laser");
Audio::PlayOneShot(laser, 0.7f /*volume*/);

// AudioClip (Unity AudioClip): frames/sampleRate/channels (моно остаётся моно),
// loopStart/loopEnd (интро + петля), loadType. DecompressOnLoad - PCM16 в RAM;
// CompressedInMemory/Streaming - в RAM сжатый .fsnd, каждый голос декодирует
// сам (сколько угодно голосов на клип). Любой клип играет AudioSource,
// PlayOneShot, PlayClipAtPoint и спатиализуется.

// SoundFont live synth - тоже через VFS.
auto sf = Assets::LoadSoundFont("fres://piano.sf2");
Audio::Current()->AddSource(sf->CreateSource());  // без этого voices не услышишь

sf->NoteOn(0 /*preset*/, 60 /*MIDI C4*/, 0.9f /*velocity [0..1]*/);
sf->NoteOff(0, 60);
sf->NoteOffAll();                                 // стоп всё

int presetIdx = sf->MidiProgramToPreset(0 /*bank*/, 40 /*program*/); // violin = 40

// SoundFont + MIDI-файл. PlayMidi тоже VFS-aware.
auto midi = sf->PlayMidi("fres://song.mid", /*loop=*/true);
Audio::Current()->AddSource(midi);
midi->Stop();

// Музыка - тот же AudioClip (.fsnd с `load stream`: 5 минут Vorbis ~5 МБ вместо
// ~110 МБ PCM). Класса Music больше нет (HARD BREAK): трек без GameObject'а -
// через AudioHandle, на объекте - AudioSource-компонент.
auto track = Assets::LoadAudioClip("fres://Music/Stage1");
AudioHandle bgm = Audio::Play(track, "Music");   // шина "Music"
bgm.SetLoop(true);                               // петля клипа: интро один раз
float t = bgm.Time();                            // позиция, секунды (rhythm/субтитры)
bgm.SetTime(60.0f);                              // перемотка на 1:00
bgm.Pause(); bgm.UnPause();
Tween::Volume(bgm, 0.0f, 1.5f).OnComplete([bgm]() mutable { bgm.Stop(); });   // fade-out
float len = track->Length();                     // длина, секунды
```

### Pitch, AudioPlayParams, фейды, лимиты

```cpp
// Одна структура параметров на все пути: Audio::Play / Audio::PlayClipAtPoint /
// AudioSource::PlayOneShot (все поля опциональны, см. Audio/AudioPlayParams.h).
AudioPlayParams p;
p.bus          = Audio::GetBus("SFX");
p.pitchRandom  = 0.06f;      // ± доля: каждый шаг/выстрел чуть другой (нет "пулемёта")
p.volumeRandom = 0.1f;
p.maxInstances = 3;          // 30 монет за кадр -> 3 чистых звона (лишние вытесняются)
p.steal        = AudioStealMode::StopOldest;   // или RejectNew - новый не играет
p.cooldown     = 0.05f;      // мин. интервал между стартами клипа
Audio::Play(footstep, p);                       // 2D
Audio::PlayClipAtPoint(shot, pos, p);           // 3D
// Прочее: pitch, delay (сек, точно до сэмпла), startDspTime (PlayScheduled по
// Audio::DspTime()), startTime / randomStart (эмбиент-петли не в унисон),
// fadeIn, loop. Отклонён лимитом/кулдауном -> невалидный AudioHandle.

// Pitch = множитель скорости (Unity): 2 - октава вверх и вдвое быстрее.
src->pitch = 1.0f + rpm * 0.002f;               // AudioSource: можно каждый кадр
h.SetPitch(1.5f);                               // конкретный звук
Tween::Pitch(h, 2.0f, 1.0f);                    // разгон
Audio::GetBus("SFX")->pitch = timeScale;        // slow-mo всей шины одной строкой
// Итог = pitch голоса × pitch шины; clamp голоса [0.05, 8].

h.Stop(0.2f);  src->Stop(0.2f);                 // плавно в ноль - без щелчка у лупов
double t = Audio::DspTime();                    // DSP-часы (кадры микса / частота)
```

- Все клипы идут через sinc-ресемплер голоса (частота клипа ≠ микса, pitch,
  шина); при скорости 1 отсчёты проходят без фильтра - pitch меняется на лету
  без щелчков, длина вывода точная (ровно до последнего кадра клипа).
- `AudioHandle::Time()` / `AudioSource::Time()` - то, что **слышно** (за вычетом
  буфера ресемплера), с учётом петли - для ритм-синхронизации.
- Лимиты/кулдаун считаются по клипу на весь движок; вытесненный экземпляр гаснет
  за 15 мс. Разброс воспроизводим: `AudioEngine::SetRandomSeed`.
- Pitch шины влияет на голоса клипов (OneShotVoice), не на SoundFont/AudioStream.

### Управление через Application

```cpp
AudioEngine& audio = app->GetAudio();
audio.SetMasterVolume(0.8f);
audio.AddSource(myCustomSource);
audio.RemoveSource(ptr);
// audio.SampleRate() - обычно 48000
```

### AudioVoice - собственный источник (бывш. AudioSource)

`AudioVoice` - базовый render-node (ренейм с `AudioSource`: имя освобождено под
Unity-компонент `AudioSource`, см. ниже). Наследуйся если нужен кастомный синтез:
```cpp
class MySrc : public AudioVoice {
    uint32_t Render(float* out, uint32_t frames) override {
        // out - interleaved stereo float32 LR, sampleRate = AudioEngine::SampleRate()
    }
    bool IsFinished() const override { return ...; }
    void Stop() override {}
};
Audio::Current()->AddSource(std::make_shared<MySrc>());
```

### AudioStream - PCM от другого потока в своей частоте (+ Resampler)

Для источников, которые генерируют звук НЕ в audio-callback'е и не в частоте
устройства: эмулятор/синтезатор игры, декодер видео, сетевой голос. Producer
(обычно game-thread, раз в кадр) пишет готовые кадры, голос ресемплирует их в
частоту устройства на audio-thread'е:
```cpp
AudioStream::Desc d;
d.sampleRate = 63360;        // частота producer'а (любая)
d.channels   = 2;            // 1 = mono в оба уха
d.latency    = 0.05f;        // целевой запас в кольце, сек
d.capacity   = 0.25f;        // ёмкость кольца: latency + самая большая пачка между двумя Render
auto stream = std::make_shared<AudioStream>(d);   // outputRate = частота текущего AudioEngine
Audio::Current()->AddSource(stream);
stream->Write(frames, count);  // interleaved float32; не блокирует, лишнее при полном кольце -> DroppedFrames()
```
- Кольцо - lock-free SPSC (один producer, audio-thread - читатель).
- **Дрейф часов** (фиксированный шаг игры против кварца звуковой карты): соотношение
  частот подстраивается в пределах ±0.5% так, чтобы запас держался около `latency`
  (пропорциональный регулятор по сглаженному заполнению); перебор > 3x цели (устройство
  стояло) срезается прыжком к цели.
- Кольцо опустело -> тишина и повторный набор `latency` (`Underruns()`), без "рваного" звука.
- Статистика: `Underruns()`, `DroppedFrames()`, `DriftRatio()`, `FillFrames()` (задержка).
- Producer пишет звук из fixed-step'а -> после hitch'а он догоняет пачкой; ограничь её
  `Time::SetMaximumDeltaTime` и заложи в `capacity`.

`Resampler` (Audio/Resampler.h) - потоковый ресемплер interleaved float32 (1..8
каналов), годится и сам по себе (WAV-экспорт, будущий `pitch`):
```cpp
Resampler rs(2);                       // Quality::Sinc (дефолт) или Quality::Linear
rs.SetRates(63360, 48000);             // или SetRatio(in / out); можно менять на лету
uint32_t used = 0;
uint32_t made = rs.Process(in, inFrames, used, out, outCapacity);  // used входа съедено, made выхода
```
- Sinc: windowed-sinc (Кайзер, beta 8, ~-80 dB), полифазная таблица 256 фаз с
  линейной интерполяцией; срез 0.94 от меньшего Найквиста (при понижении частоты это
  анти-алиасинг); ширина ядра растёт при сильном понижении (до 128 отсчётов).
- **Ядра общие и неизменяемые** - по корзинам полосы среза с шагом 1/8 октавы
  (полоса корзины не шире нужной: без алиасинга, уже максимум на ~9%), строятся
  один раз на процесс. `SetRatio` строит недостающее (не для audio-thread'а);
  `SetRatioRealtime` - для audio-thread'а: ничего не строит, при промахе берёт
  ближайшее более узкое готовое и заказывает нужное (строит
  `Resampler::BuildRequestedKernels`, его зовёт `AudioEngine::Update` раз в кадр).
  `Resampler::PrepareRatio(r)` - построить заранее. Окно держит историю под самое
  широкое ядро - смена ядра на лету без щелчка. `Process` не аллоцирует.
- ratio 1 на целой позиции - отсчёты как есть (без фильтра, та же задержка).
- `InputPosition()` - позиция входа следующего выходного кадра (точная длина/время).
- Задержка ~ полуширины ядра входных кадров (первый выход совпадает по времени с первым входом).

### Spatial audio (AudioListener / AudioSource-компонент / AudioHandle)

Полное руководство - **[docs/AudioSpatial.md](docs/AudioSpatial.md)**. Кратко:

- **`AudioListener`** (Scene/) - "уши" сцены (singleton, как `Camera::MakeMain`;
  обычно на камере). Каждый кадр пушит позу (`transform` + velocity) в движок.
- **`AudioSource`-компонент** (Scene/, Unity-parity) - эмиттер: `clip/loop/mute/
  volume/spatialBlend/panStereo/min-maxDistance/rolloffMode(+customRolloff)/
  outputBus` + `Play/Stop/Pause/UnPause/PlayOneShot/IsPlaying/SetTime/Time`.
  Привязан к GameObject -> глохнет со сценой (`OnDisable` детачит голоса).
- **2D/3D**: `spatialBlend` 0 (panStereo, центр **0 dB**) .. 1 (equal-power пан +
  затухание Log/Linear/Custom, mono-downmix, gain-ramp). **Чистое стерео** (как
  Unity без HRTF-плагина); HRTF/surround - Phase-2 через `ISpatializer`-seam.
- **Engine-scoped** (полный контроль у игры, НЕ глушится на scene-swap):
  `Audio::PlayOneShot(clip)` (2D блип), `Audio::PlayClipAtPoint(clip, worldPos)`
  (позиционный, **переживает эмиттер** - звук взрыва/смерти), `Audio::StopAll()`
  / `StopAll(bus)` (явный рез).
- **`AudioHandle`** (выше Unity - там `void`): `PlayOneShot`/`PlayClipAtPoint`
  возвращают невладеющий handle на конкретный звук:
  ```cpp
  AudioHandle h = Audio::PlayClipAtPoint(whoosh, pos, 1.0f);
  h.SetPosition(rocketPos); h.SetVolume(0.5f); if (cancel) h.Stop();
  ```
  `weak_ptr` -> не держит голос, не dangling'ует (доигравший -> тихий no-op),
  утечек/ручной очистки нет (владелец - движок, авто-cleanup на `IsFinished`).
- **Phase-2** (warn-once при != дефолт): `dopplerLevel`/`spread`, HRTF. (`pitch`
  работает - см. "Pitch, AudioPlayParams".)
  Музыка/радио в мире - обычный AudioClip (`load stream`) на AudioSource.

### Анализ звука - спектр и отсчёты микса (визуализаторы, свет в такт)

```cpp
#include <Fire2D/Audio/AudioAnalysis.h>
float spectrum[1024];
Audio::GetSpectrumData(spectrum, -1, FFTWindow::BlackmanHarris);   // Unity AudioListener.GetSpectrumData
// полоса k ~ k * SampleRate / 2048 Гц; синусоида полной громкости даёт ~1 в своей полосе
float wave[512];
Audio::GetOutputData(wave, 0);                // последние отсчёты: 0 - левый, 1 - правый, -1 - среднее
Audio::Fft(complexData);                      // radix-2 на месте (+ inverse); Audio::WindowWeight(w, i, n)
```
- Источник - итоговый микс после громкости мастера: `AudioEngine::OnData` в конце пишет его в
  кольцо (`kOutputTapFrames` = 8192 стереокадров, один писатель - audio-thread, без блокировок);
  читатель копирует последние кадры (`AudioEngine::GetOutputData`).
- Спектр - БПФ последних `2 * size` отсчётов с окном (`FFTWindow`: Rectangular, Triangle, Hamming,
  Hanning, Blackman, BlackmanHarris - имена Unity), амплитуды с поправкой на сумму окна. size -
  степень двойки 64..4096, иначе нули; без движка - нули.
- Тесты: EngineTests `AudioAnalysis` (БПФ против известных ответов, окна, синус 1500 Гц через
  микшер без устройства -> пик в полосе 32 из 512 с амплитудой синуса).

### Threading

- Audio callback - RT-thread miniaudio
- `AudioEngine::m_Mutex` защищает список источников + listener-снимок (держится
  весь `OnData`, поэтому отдельный lock-free handoff для listener'а не нужен)
- Voice-транспорт (`Stop/Pause/Seek/Loop`) и spatial-параметры - atomic / no-tear
  aligned (cursor приватен для audio-thread'а; gain-ramp поглощает staleness)
- `SoundFont::m_Mutex` защищает все tsf-вызовы (NoteOn/NoteOff из game thread vs tsf_render из audio thread)
- Contention низкий - tsf_render занимает ~мс. Для тысяч событий/сек потребуется SPSC-очередь, но в v1 не нужно

### Ограничения

- MIDI events фаерятся в начале audio-блока, не sample-accurate (на буфере ~10мс незаметно)
- Спатиализуется любой AudioClip (голос lock-free: распакованный PCM16 либо свой
  декодер у сжатого) - диегетическая музыка через AudioSource работает
- `Streaming` v1 = сжатый .fsnd в RAM (декод голосом на audio-thread'е); чтение
  с диска кусками + декод на рабочем потоке - следующий шаг (без перекука ассетов)
- НЕ сделано: доплер / spread, фильтры на голос (low/high-pass), HRTF/surround,
  DSP-эффекты на шинах (reverb/limiter), Vorbis-энкодер в
  туле (сейчас vorbis = только .ogg как есть), SF2→SF3-запекание, .soundcue
- Есть: .fsnd (PCM16/QOA/Vorbis, load types, петля), mixer-шины (AudioBus),
  2D/3D-spatial, AudioHandle (loop/seek/time), AudioStream (PCM от другого потока
  в любой частоте), Resampler

---

## Debug Draw + LineRenderer

### Immediate-mode debug overlay

```cpp
// Вызывай из OnUpdate, OnLateUpdate, Renderer::Render - откуда угодно внутри кадра.
// Каждый вызов живёт ОДИН кадр, буфер очищается автоматически.
Debug::DrawLine(a, b, color, thickness);           // отрезок
Debug::DrawBox(rect, color, thickness);            // AABB
Debug::DrawOBB(center, halfSize, rot, color);      // повёрнутый бокс
Debug::DrawCircle(center, radius, color);          // окружность
Debug::DrawRay(origin, dir, length, color);        // луч
Debug::DrawArrow(from, to, color);                 // стрелка
Debug::DrawCross(center, size, color);             // крестик +
```

Рисуется **поверх всего** - последняя фаза Scene::Render. Thickness в мировых единицах (мин. 0.02-0.05 чтобы было видно).
Батч Debug - **отложенный** (`LineBatch::SetDeferred`): копится весь кадр (с OnUpdate, до
очистки кадра) и рисуется одним End() - без промежуточных сбросов (раньше каждый
DrawCircle/DrawPolyline сбрасывал накопленное до очистки - видна была только последняя
фигура); больше 4096 линий - буфер растёт, рисуется кусками.

### LineRenderer - компонент

```cpp
auto* lr = AddComponent<LineRenderer>();
lr->color     = { 1, 0.5f, 0, 0.8f };
lr->thickness = 0.1f;
lr->closed    = false;
lr->SetPoints({{0,0}, {2,1}, {4,0}});
// или: lr->AddPoint(newPt);
```

Persistent линия (trail, trajectory, rope). Рендерится автоматически в том же LineBatch.

### LineBatch (низкоуровневый)

```cpp
Graphics::LineBatch batch(4096);
batch.Begin();
batch.AddLine(a, b, color, thickness);
batch.AddCircle(center, radius, color, thickness, segments);
batch.End(); // flush draw call
```

---

## Tilemap - chunked sparse grid + per-tile logic

Для платформеров, top-down игр, tile-based уровней. Хранение sparse через chunks
(32×32), рендер batched с frustum culling, per-tile поведение через `TileBehavior`.

### Быстрый старт

```cpp
auto ts = std::make_shared<Tileset>();
ts->atlas    = Assets::LoadTexture("tiles.png"); // 4×1 atlas 16px тайлов
ts->tileSize = 1.0f;                              // размер в мире

ts->DefineFromGrid(TILE_GROUND, /*col=*/0, /*row=*/0, 16, /*solid=*/true);
ts->DefineFromGrid(TILE_SPIKE,  1, 0, 16, false,
                    std::make_shared<SpikeBehavior>());
ts->DefineFromGrid(TILE_COIN,   2, 0, 16, false,
                    std::make_shared<CoinBehavior>());

// Slope-тайлы: последний параметр TileShape (см. подсекцию Slopes ниже)
ts->DefineFromGrid(TILE_SLOPE_R, 4, 0, 16, true, nullptr, 0,
                    TileShape::SlopeUpRight);   // ◢
ts->DefineFromGrid(TILE_SLOPE_L, 5, 0, 16, true, nullptr, 0,
                    TileShape::SlopeUpLeft);    // ◣

// Tilemap - GameObject (держит chunks + TileBehavior); рендерится через
// дочерний TilemapRenderer-компонент (Background queue 1000).
auto* map = Instantiate<Tilemap>(ts);
map->LoadFromGrid({ {1,1,1}, {1,0,2} });  // row 0 = верх
// или map->LoadCSV("level1.csv");
```

### Per-tile logic

```cpp
class SpikeBehavior : public TileBehavior {
    void OnEnter(Tilemap& m, int tx, int ty, GameObject* other) override {
        if (auto* p = dynamic_cast<Player*>(other)) p->Die();
    }
    // Также OnStay, OnExit, OnTileUpdate (если нужен тик - override WantsTick() → true)
};
```

Один экземпляр behavior на тип тайла (Flyweight). Per-tile state (например
"эта монета уже собрана") - через `map->SetTile(x, y, 0)` (удалить тайл).

### API

```cpp
// Клетки
TileId      GetTile(int x, int y) const;
void        SetTile(int x, int y, TileId id);
const TileDef* DefAt(int x, int y) const;
bool        IsSolid(int x, int y) const;

// Координаты
Vec2 GridToWorld(int x, int y) const;    // центр клетки
void WorldToGrid(Vec2 world, int& x, int& y) const;  // floor

// Коллизии: per-tile queries + contact generation. В PhysicsWorld тайлы
// участвуют через TilemapCollider (per-tile manifolds, НЕ миллион колайдеров).
std::vector<std::pair<int,int>> OverlapSolidTiles(Rect worldRect) const;
int CollectAABBContacts   (Vec2 c, Vec2 halfSize, Contact* out, int maxOut) const;
int CollectCapsuleContacts(Vec2 c, float radius, float halfHeight, Contact* out, int maxOut) const;
Rect ComputeUsedBounds() const;             // AABB занятых chunks (broadphase)

// Raycast по сетке (Amanatides-Woo DDA): box-тайлы и slope-клинья, normal
// наружу solid'а, старт внутри solid'а = hit на t=0. Через TilemapCollider
// автоматически участвует в Physics::Raycast/RaycastAll.
struct RayHit { bool hit; float distance; Vec2 point, normal; int tx, ty; };
RayHit RaycastGrid(Vec2 origin, Vec2 dir /*unit*/, float maxDistance) const;

// Kinematic movement + collision resolve (convenience, без PhysicsWorld)
struct MoveResult { Vec2 position; bool hitX, hitY, grounded, ceiling; };
MoveResult MoveAABB   (Vec2 center, Vec2 halfSize, Vec2 delta) const;   // box-only, slopes НЕ видит
MoveResult MoveCapsule(Vec2 center, float radius, float halfHeight, Vec2 delta,
                       float groundSnap = 0.0f,
                       float maxFloorAngle = 0.785f) const;             // slopes + snap + slope limit

// События игра вызывает вручную при смене клетки
void NotifyEnter/Stay/Exit(int x, int y, GameObject* other);
```

### Идиома movement в платформере

```cpp
void OnUpdate(float dt) override {
    // ... gravity + input → velocity ...
    auto res = map->MoveAABB(transform.position(), { 0.45f, 0.45f }, velocity * dt);
    transform.SetPosition(res.position);
    if (res.hitX) velocity.x = 0;
    if (res.hitY) velocity.y = 0;
    grounded = res.grounded;

    // Триггер-ивенты при смене клетки
    int tx, ty;
    map->WorldToGrid(res.position, tx, ty);
    if (tx != lastTx || ty != lastTy) {
        map->NotifyExit (lastTx, lastTy, this);
        map->NotifyEnter(tx,     ty,     this);
        lastTx = tx; lastTy = ty;
    }
}
```

### Slopes (TileShape)

Solid-тайл может быть склоном - `TileDef::shape` / последний параметр
`DefineFromGrid`. Enum `TileShape` ([Tilemap/TileShape.h](fire2dengine/include/Fire2D/Tilemap/TileShape.h)):

| Shape | Поверхность (local 0..1) | Вид |
|---|---|---|
| `Box` | весь тайл solid | ■ |
| `SlopeUpRight` | 45°, низ-лево → верх-право | ◢ |
| `SlopeUpLeft` | 45°, верх-лево → низ-право | ◣ |
| `SlopeUpRightLow/High` | 22.5° двух-тайловая пара (0→0.5, 0.5→1) | подъём вправо |
| `SlopeUpLeftLow/High` | зеркало (Low у правого края) | подъём влево |
| `SlopeUpRight/LeftSteepLow/High` | 63.4° (2:1) ВЕРТИКАЛЬНАЯ пара | steep-стена |
| `CeilingDownRight/Left` | 45° свод: solid ВЫШЕ кромки | ◥ ◤ |
| `CeilingDownRight/LeftLow/High` | 22.5° ceiling-пары | пологий свод |

Floor-тайл solid НИЖЕ линии от (0,hL) до (1,hR) в локальных координатах,
ceiling - ВЫШЕ. Steep-высоты выходят за [0,1] (Low: 0→2, High: -1→1) и
клиппятся в бокс клетки; поверхность стека - подъём 2 за ширину тайла,
плато ставится СПРАВА/СЛЕВА от High-тайла (поверхность кончается в его
верхнем углу). `TileShape_SurfaceHeights(shape, hL, hR)` отдаёт высоты
линии; `TileShape_EdgeSolidInterval` - solid-интервал на грани.

**Steep + maxFloorAngle**: при дефолтных 45° steep-поверхность НЕ пол -
тело сползает (готовые slide-зоны). `maxFloorAngle = 70°*Deg2Rad` делает
их карабкаемыми. **Ceiling**: голова скользит вдоль свода в прыжке
(ceiling-вертикализация), верх ceiling-тайла - полноценный пол (на нём
стоят). AABB-путь angle-лимита не имеет (вертикальные контакты).

**Как это работает**: slope-тайлы эмитят контакты прямо в
`CollectCapsuleContacts`/`CollectAABBContacts` - capsule получает контакты
с наклонной нормалью (resolve вертикализует их floor-вертикализацией),
AABB получает вертикальные контакты (pen = вертикальная глубина deepest
угла под поверхностью). Никакой отдельной slope-логики в Sweep/Body нет -
весь существующий путь (TilemapCollider → SweepCapsule/SweepAABB →
KinematicBody2D) работает со склонами автоматически.

**Surface-aware internal-edge filtering**: вертикальные грани box-тайлов
рядом со склоном фильтруются по `NeighborSurfaceY` - стык склона с плато
не даёт фантомной стены/подскока, стык двух 22.5°-тайлов непрерывен.

**Спуск без отрыва** - floor snap: `KinematicBody2D::floorSnapLength`
(default 0.4) или параметр `groundSnap` в `SweepCapsule`/`MoveCapsule`.
Без него тело на спуске с плато на склон коротко "летит".

Рецепт платформера со склонами - ничего нового:
```cpp
map->AddComponent<TilemapCollider>();
auto* col  = player->AddComponent<CapsuleCollider>(0.3f, 0.5f);
auto* body = player->AddComponent<KinematicBody2D>();   // snap уже включён
```

v1 ограничения slopes: фиксированные углы (45°/22.5°/63.4° floor,
45°/22.5° ceiling; steep-ceiling нет), `MoveAABB` (legacy direct API)
склоны не видит - используй MoveCapsule или PhysicsWorld-путь.

### One-way (jump-through) платформы

`TileDef::oneWay = true` (или последний параметр `DefineFromGrid`) - тайл
solid ТОЛЬКО сверху: тело приземляется и стоит на верхней грани, но
проходит сквозь снизу и с боков. v1: только верхняя грань box-формы
(shape игнорируется для oneWay); рейкасты/LOS проходят насквозь;
динамические Rigidbody2D проваливаются (kinematic-путь - основной).

```cpp
ts->DefineFromGrid(TILE_PLATFORM, col, row, 16, /*solid=*/true,
                   nullptr, 0, TileShape::Box, /*oneWay=*/true);
```

**Механика бесплатна** (zero game-code): движок различает приход по
позиции на старте кадра (низ тела >= верх платформы → "сверху" → solid;
ниже → проход насквозь). Приземление, стояние/ходьба, прыжок вверх
сквозь снизу - всё само.

**Drop-through** (провалиться, типично down+jump) - два API на
`KinematicBody2D`:
```cpp
if (body->IsOnFloor() && Input::IsKeyPressed(Key::Space)) {
    if (Input::IsKeyDown(Key::Down)) body->DropThroughOneWay();  // таймер
    else                             body->velocity.y = jumpV;
}
```
- `DropThroughOneWay(duration = -1)` - взводит внутреннее окно (default
  `dropThroughDuration = 0.12`s; для толстых платформ/слабой гравитации
  передай больше - таймер должен прожить, пока тело уйдёт НИЖЕ).
- `ignoreOneWay` (bool) - полный ручной контроль. При ИЗМЕНЕНИИ значения
  между кадрами внутренний таймер сбрасывается (ручной флаг главный).
- Effective ignore = `ignoreOneWay || таймер > 0`.

Низкоуровнево: `SweepCapsule/SweepAABB(..., ignoreOneWay)` и
`ICompositeCollider`-контакты гейтятся `oneWayRefBottom` (низ тела в
начале move'а; drop-through = `-FLT_MAX`).

v1 ограничения one-way: только "пол" (solid сверху; боковые/потолочные
one-way - расширение позже), `Tilemap::MoveCapsule` drop-through не
прокидывает (используй PhysicsWorld/KinematicBody2D-путь), per-entity
правила прохода - через layer-masks (пока нет). Быстрое падение
(тело за кадр проскочило НИЖЕ дна платформы) проходит насквозь, а не
ловится - тонкая платформа не CCD'ится (как и большинство движков);
обычные скорости приземляются штатно.

**NB для game-кода**: `IsSolid(x,y)` возвращает true для one-way тайла
(он solid) - ручная проверка "стою на земле" через IsSolid сочтёт
one-way полностью твёрдым (неверно снизу) - используй `IsOnFloor()`
тела. `OverlapCircle/OverlapBox` НЕ видят one-way (по умолчанию они
"пришли не сверху") - ground-check через Overlap на one-way не сработает,
опирайся на `KinematicBody2D::IsOnFloor()`.

### Атлас-совет

`DefineFromGrid` автоматически применяет **half-texel inset** к UV - защита от
texel-bleeding при движении камеры. Никаких артефактов на границах тайлов.

Для процедурных атласов ставь `opts.flipY = true` (source row 0 = верх на экране).

### Ограничения v1

- Slopes: фиксированные углы (floor 45°/22.5°/63.4°, ceiling 45°/22.5°; произвольные углы, steep-ceiling, rotated tiles - TODO)
- Нет Tiled JSON loader (только CSV и LoadFromGrid)
- `OnTileUpdate` обходит все занятые клетки - дорого на большой карте (отсекается через `WantsTick()`)

---

## UI - Canvas / Graphic / Image / Text + SDF (Unity-style, TMP-inspired)

`Fire2D::UI::Canvas` + `RectTransform` + `Image` - UI-система в духе Unity uGUI.
Все публичные UI-типы находятся в `Fire2D::UI`. UI-элементы живут в
**reference pixel** пространстве (логические 1920×1080 или другое),
`CanvasScaler` переводит их в screen pixels автоматически.

### Быстрый старт

```cpp
auto* canvas = Instantiate<UI::Canvas>();
canvas->referenceResolution = { 1920, 1080 };
canvas->matchWidthOrHeight  = 0.5f;          // 0=width, 1=height, 0.5=log-blend

auto* btn = Instantiate<GameObject>();
btn->SetParent(canvas);                       // ← все UI-узлы дети Canvas'а

auto* rt = btn->AddComponent<UI::RectTransform>();
rt->anchorMin = rt->anchorMax = { 0.5f, 0.5f }; // pinpoint-центр
rt->pivot     = { 0.5f, 0.5f };
rt->sizeDelta = { 200, 60 };
rt->anchoredPosition = { 0, 0 };

auto* img = btn->AddComponent<UI::Image>();
img->color = { 0.3f, 0.6f, 1.0f, 1.0f };       // без texture → закрашенный rect
```

### ITransform - общий контракт

`Math::ITransform` объявляет `position()/rotation()/scale()/SetPosition()` -
реализован И обычным `Transform` (на GameObject), И `RectTransform`. Можно писать
код, который работает с любым видом трансформа.

### RectTransform anchors

- `anchorMin == anchorMax` (pinpoint): элемент приколочен к точке, `sizeDelta`
  = его размер, `anchoredPosition` = offset pivot'а от точки якоря.
- `anchorMin != anchorMax` (stretched): элемент тянется. Финальный размер =
  `anchor_span * parent_size + sizeDelta`.

Примеры:
| Что | anchorMin | anchorMax | pivot | sizeDelta | anchoredPosition |
|---|---|---|---|---|---|
| Центр | (0.5,0.5) | (0.5,0.5) | (0.5,0.5) | (W,H) | (0,0) |
| Верх-лево | (0,1) | (0,1) | (0,1) | (W,H) | (margin, -margin) |
| Низ stretch | (0,0) | (1,0) | (0.5,0) | (extra, H) | (0, margin) |
| Полный stretch | (0,0) | (1,1) | (0.5,0.5) | (-padX*2,-padY*2) | (0,0) |

`GetRect()` возвращает финальный AABB в canvas-pixel space (bottom-left + size).
`hitSlop` (Vec2, canvas pixels) расширяет область попадания без изменения layout
и рендера; `GetHitRect()` возвращает rect + hitSlop с каждой стороны. Для мелких
touch-контролов цель обычно доводят до 48 dp; в UiDemo это делается через
`Platform::GetAndroidDensityScale()` и текущий Canvas scale.

### Иерархия

`SetParent` на уровне GameObject. RectTransform смотрит у parent.GameObject
есть ли свой RectTransform - если да, использует его rect. Если нет (родитель
- сам Canvas или ванильный GameObject) - берёт `Canvas::ReferenceRect()`
({0,0,refW,refH}). Fallback на отсутствие Canvas - 1920×1080.

### CanvasScaler - режимы

Unity-equivalent. `Canvas::uiScaleMode` + `Canvas::screenMatchMode` определяют,
как reference resolution мапится на screen pixels:

| Mode | Что делает | Use case |
|---|---|---|
| `ConstantPixelSize` | `scale = scaleFactor`, canvas = screen pixels. UI всегда одного пиксельного размера независимо от разрешения | Pixel-perfect UI, retro |
| `ScaleWithScreenSize` + `MatchWidthOrHeight` | `scale = exp(lerp(log(sW), log(sH), match))`, где `sW = screenW/refW`, `sH = screenH/refH`. `match=0` - фиксируем ширину, `match=1` - высоту, `0.5` - log-blend | Большинство 2D игр |
| `ScaleWithScreenSize` + `Expand` | `scale = min(sW, sH)` - канвас расширяется ≥ reference. Reference всегда виден целиком, по одной оси лишнее место | Гарантия, что весь UI всегда виден |
| `ScaleWithScreenSize` + `Shrink` | `scale = max(sW, sH)` - канвас сжимается ≤ reference. Reference обрезается по одной оси | Когда лучше отрезать края, чем шкалить |

`canvasW/H = screenW/H / scale` - фактический размер canvas-space.
UI камера: `SetViewSize(canvasH)`, position = `(canvasW/2, canvasH/2)`.

CanvasScaler разворачивается **каждый кадр** - UI пересобирается при ресайзе автоматически.

`Constant Physical Size` (DPI-based) - НЕ реализован, нужен для мобильных.

### Render flow

Canvas - `GameObject`, держит CanvasScaler-state + дочернюю UI-иерархию.
Рисует себя через внутренний **CanvasRenderer**-компонент (фиксированный
queue 4000 = UI overlay, выше transparent 3000) в общем sorted-проходе
Scene::Render:
1. Save MainCamera
2. Конфигурирует UI-камеру (CanvasScaler) → MakeMain
3. Рекурсивно обходит дочерние GameObject - каждый с `Image + RectTransform`
   рисуется через внутренний SpriteBatch
4. Восстанавливает прежний MainCamera

Несколько Canvas в сцене - порядок по `Canvas::sortOrder` (TODO: сейчас рисуются
в порядке Instantiate). Внутри одного Canvas - порядок отрисовки = порядок
обхода детей (Unity convention).

### Демо

`demos/UiDemo/` - HP-бар (растянут по нижнему краю, ширина пульсирует через
`Mathf::PingPong`, цвет green→yellow→red), score-иконка в правом верхнем углу
(круг, pulse-анимация через localScale), центральный logo (медленно вращается
через localRotation). Поресайзь окно - углы остаются на местах. Клавиши 1..6
переключают режимы CanvasScaler:

| Key | Mode |
|---|---|
| 1 | ConstantPixelSize |
| 2 | ScaleWithScreenSize + MatchWidth (match=0) |
| 3 | ScaleWithScreenSize + MatchHeight (match=1) |
| 4 | ScaleWithScreenSize + Match log-blend (match=0.5) |
| 5 | ScaleWithScreenSize + Expand |
| 6 | ScaleWithScreenSize + Shrink |

### Шрифты и текст (Fire2DFontc → .fnt, UI Text, мировой TextRenderer)

Один формат `.font`, два **типа** шрифта - первая строка объявления. `tools/Fire2DFontc`
пекёт `.font` offline в `.fnt`, runtime только читает blob (stb_truetype живёт в туле).
Демо: `demos/FontDemo` (гибридный HUD-шрифт, пиксельный шрифт из листа, SDF),
`demos/UiDemo` (SDF UI).

| `type` | Источники глифов | Рисуется | Для чего |
|---|---|---|---|
| `sdf` | TTF/OTF (`source`) → своё поле расстояний (R8) | SDF_Text: любой размер, поворот, `<b>` толщиной | заголовки, UI, подписи в мире |
| `bitmap` | **в любом сочетании**: TTF (`source`), BMFont (`bmfont`), листы (`sheet { }`), отдельные картинки (`glyph "c" image`) - копируются в свой атлас; атласы спрайтов (`atlas { }`) - **без копии**, их текстурой | как спрайты; пиксельный - целый масштаб + сетка | пиксель-арт шрифты, HUD-цифры и значки |

**Страницы** bitmap-шрифта: страница 0 - свой атлас (всё, что скопировано); 1..N -
атласы спрайтов (глиф рисуется текстурой атласа - пиксели не дублируются, текст и
спрайты атласа батчатся вместе). Смена страницы внутри строки = новый draw call
(значки и цифры из одного атласа - один вызов).

```
assets/Fonts/X.font (+ TTF / листы / BMFont / картинки / .spriteatlas) → Fire2DFontc
    → library/Fonts/X.fnt → .fres "Fonts/X" → Assets::LoadFont("fres://Fonts/X")
```

`fire2d_add_assets` кукает `.font` сам; ключ в `.fres` - путь от `assets/` без
расширения (`assets/Fonts/X.font` → `fres://Fonts/X`). Файлы-источники (листы, картинки
`glyph image`, страницы BMFont, TTF внутри assets/) отдельными ассетами НЕ пакуются;
атласы спрайтов - обычные ассеты (пакуются сами, шрифт на них ссылается). depfile:
правка любого источника (вкл. атлас и его картинки) перекукивает шрифт. Явно:
`fire2d_add_font(TARGET T ASSET assets/Fonts/X.font [REL_DIR Fonts] [OUTPUT_DIR dir])`.

Ошибки сборки - с номером строки и подсказкой ("'padding' does not apply to a bitmap
font - it is for sdf (padding is the SDF spread)", "'grid' goes inside sheet { } or
atlas { }", "atlas has no sprite \"coin\" (it has: heart)"). HARD BREAK: `.font` без
`type` первой строкой, `render`, `atlas <число>`, `type sprite` - громкие ошибки с
подсказкой, чем заменить.

#### `type sdf` - из TTF/OTF

```
font "UI" {
    type       sdf
    source     "Inter.ttf"            // от .font или абсолютный путь
    pixel_size 48                     // базовый размер атласа (= baseSize)
    padding    6                      // запас поля расстояний вокруг глифа, px
    max_size   2048                   // МАКС. сторона атласа (берётся наименьший POT, что влезает)
    kerning    true                   // kern-таблица TTF (дефолт true)
    glyphs {
        range 32 126
        range 0x0400 0x045F           // кириллица + Ё/ё
        chars "→←★"                   // UTF-8; отсутствующие в шрифте - warning поимённо
    }
}
```

#### `type bitmap` - растр, источники вперемешку

```
font "Hud" {
    type bitmap

    // --- задают метрики строки (одно из двух, не обязательно) ---
    source "m5x7.ttf"  pixel_size 16  glyphs { range 32 126 }   // TTF (+ kerning, max_size)
    // bmfont "fancy.fnt"                                        // BMFont / Hiero / Littera

    // --- лист глифов: копируется в свой атлас ---
    sheet "PixelFont.png" {           // можно несколько sheet { }
        grid  6 8 [offset X Y] [spacing X Y]   // сетка; за ней chars - по клеткам
        chars " !\"#$%&'()*+,-./0123456789:;<=>?"   // слева направо, сверху вниз;
        chars "АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ"   // chars подряд продолжают друг друга
        grid  6 8 offset 0 40         // ещё сетка той же картинки (перешагнуть кусок)
        chars "♥●"
        baseline 7                    // строка клетки, на которой стоят буквы (0 - верх)
        glyph "Щ" rect 90 40 7 9      // глиф вне сетки: свой прямоугольник
    }

    // --- атлас спрайтов: БЕЗ копии, глифы рисуются его текстурой ---
    atlas "HudSprites.spriteatlas" {  // от папки .font; можно несколько atlas { }
        grid  6 8  chars "0123456789" // клетки картинки атласа (только атлас "как есть")
        glyph "●" sprite "coin"       // глиф = спрайт атласа по имени (любой атлас)
    }

    // --- отдельная картинка на глиф: копируется в свой атлас ---
    glyph "★" image "star.png" [offset DX DY] [advance N]   // низ картинки - на базовой линии

    // --- общие ---
    baseline       7                  // дефолт = высота клетки (низ клетки)
    letter_spacing 1                  // px между буквами (дефолт 1; моноширинный - 0)
    space_width    3                  // ширина пробела (дефолт - полклетки)
    line_height    9                  // высота строки (дефолт - клетка + 1)
    proportional   true               // true (дефолт): ширина буквы = её непрозрачные
                                      // столбцы; false - моноширинный, буква = клетка
    case_fallback  true               // нет строчных - рисуются прописными (и наоборот;
                                      // латиница + кириллица + Ё), кернинг тоже переносится
    color          auto               // свой атлас: auto | mono | keep (см. ниже)
    filter         nearest            // свои пиксели: nearest (дефолт) | linear
    kern  "AV" -1                     // ручной кернинг, px шрифта (перекрывает источник)
    glyph "1" offset 0 0 advance 6    // подгонка любого глифа: сдвиг и/или advance
}
```
- **Метрики строки**: TTF / BMFont (если есть), иначе сетки листов и атласов; значки
  (`rect` / `sprite` / `image`) строку не раздувают (только если сеток нет вовсе).
  `source` + `bmfont` вместе - ошибка (оба задают метрики).
- **TTF** в bitmap: `filter nearest` (дефолт) - жёсткий порог покрытия + целые метрики
  (пиксельные TTF: Press Start 2P, m5x7... при `pixel_size` = родной размер);
  `filter linear` - сглаженный растр, чёткий ровно в `pixel_size`.
- **BMFont**: метрики/кернинг из файла, страницы рядом; `info smooth=0` → пиксельный.
- **atlas { }**: атлас собирается внутри Fire2DFontc той же функцией, что и
  Fire2DAtlasc (`Fire2DAtlasBuild`) - прямоугольники и размер текстуры совпадают с
  настоящим атласом. `grid` / `glyph rect` - пиксели картинки атласа: только атлас
  "как есть" (`repack false`, дефолт для `image`); перепакованный атлас - только
  `glyph "c" sprite "name"`. Путь атласа хранится от папки шрифта (`"HudSprites"`,
  `"../Sprites/Hud"`) - в паке папки assets/ повторяются. Два блока одного атласа -
  одна страница. Фильтр - у атласа (`filter nearest` в `.spriteatlas`): пиксельному
  шрифту с не-Nearest атласом - warning.
- **Цвет своего атласа** (листы / BMFont / картинки): **mono** - R8 (только alpha),
  текст **тонируется** `color`. **keep** - RGBA, свои цвета (`color` их УМНОЖАЕТ: белый -
  как есть; `<color=#FFFFFF40>♥</color>` - затемнить). **auto** (дефолт) - R8, если весь
  рисунок одного серого тона (белый / чёрный / серый шрифт), иначе RGBA (цветная
  картинка, даже одноцветная - золотая звезда - сохраняет цвет). Глифы из атласов
  спрайтов - всегда своими цветами.
- Пустая клетка в `chars` (кроме пробела) - warning "drawn as a space"; нехватка
  клеток, `chars` без `grid`, дубль символа (между любыми источниками), `kern`/`glyph`
  для символа вне шрифта, неизвестное имя спрайта - ошибка с номером строки.

#### Данные шрифта (`IO::FontData`) и формат `.fnt` v3

Как у текстур / моделей / звука: `Font` о файлах не знает, создаётся из данных.
```cpp
IO::FontData data;   // type, baseSize/ascent/descent/lineGap, pixel, sdfPadding,
                     // characters (кодовая точка + FontGlyph), kerning, spriteAtlases (страницы 1..N),
                     // atlasTexture (страница 0: IO::TextureData R8 / RGBA8, один уровень; без уровней - нет)
IO::ReadFontData(std::move(fileBytes), data, &error);   // пиксели атласа - без копии
std::vector<uint8_t> file = IO::WriteFontData(data);    // Fire2DFontc пишет так
auto font = Graphics::Font::Create(data);                // атласы спрайтов - BindAtlas / Assets::LoadFont
```
- `IsValid` (чтение и запись проверяют): тип, символы есть и не повторяются, у глифа с
  пикселями есть страница, SDF - только свой атлас, свой атлас - R8 / RGBA8 в один уровень
  сверху вниз, у ссылки на атлас спрайтов - путь и размер. Битые данные Fire2DFontc
  теперь ловит при куке (раньше - рантайм при загрузке).
- `HasOwnAtlas()`, `IsColored()` (RGBA-атлас или атласы спрайтов). Шрифт можно собрать
  кодом (глифы из атласа спрайтов - без своих пикселей).
- Файлы (`IO/Font/`): `FontData.h`, `FontCharacter.h`, `FontKerningPair.h`,
  `FontAtlasReference.h`, `FontSerialization.h` (чтение/запись - единственное место,
  знающее `.fnt`; только заголовки), `Layout/` (`FntHeader` / `FntKerning` / `FntAtlasRef`,
  `FntGlyph`, `FntFlags` - байты файла). `Graphics/Text/FontType.h` - тип шрифта.
- Раскладка: `FntHeader` (64 B: ascent/descent/lineGap/pixelSize, `type` `kFntType_Sdf/Bitmap`,
  flags `kFntFlag_RGBA | kFntFlag_Pixel`, kerningCount, atlasRefCount, stringPoolSize)
  + `FntGlyph[]` (44 B: UV top-down в текстуре своей страницы + `page`)
  + `FntKerning[]` (12 B) + `FntAtlasRef[]` (16 B: размер текстуры + путь атласа в пуле)
  + пул строк + свой атлас (R8 или RGBA8, top-down; 0x0 - нет).
  Старый `.fnt` → ошибка "re-cook the font" (HARD BREAK v2→v3).
- **HARD BREAK (2026-11)**: `Font::FromFile / FromMemory` удалены -> `IO::ReadFontData` +
  `Font::Create` (по пути - `Assets::LoadFont`); `Graphics/Text/FontBinary*.h`
  (`FontBinaryHeader`, `kFontType_*`, `kFontFlag_*`) -> `IO/Font/Layout/Fnt*.h` (`IO::FntHeader`,
  `kFntType_*`, `kFntFlag_*`); `FontType` - в `Graphics/Text/FontType.h` (через `Font.h` - как
  раньше). Запечённые шрифты байт в байт прежние. Async preload разбирает шрифт на рабочем
  потоке (на главном - только текстура атласа).

#### Runtime

```cpp
auto font = Assets::LoadFont("fres://Fonts/Pixel");   // атласы спрайтов шрифта грузятся сами
font->Type();                                   // FontType::Sdf | Bitmap
font->BaseSize(); font->Ascent(); font->Descent(); font->LineHeight();
font->IsPixel(); font->IsColored();             // Nearest+сетка / цветные глифы
font->Kerning('A', 'V');                        // px шрифта, 0 если пары нет
font->PageTexture(glyph->page);                 // 0 - свой атлас, 1..N - атласы спрайтов
font->AtlasCount(); font->AtlasReference(i); font->BoundAtlas(i); font->IsReady();

// UI (внутри Canvas):
auto* t = go->AddComponent<UI::Text>();         // + RectTransform
t->font = font; t->text = "♥♥♥ ●042"; t->fontSize = 48;   // canvas-px на baseSize
t->alignH = UI::TextAlign::Left; t->alignV = UI::VertAlign::Top;
t->richText = true; t->pixelSnap = true;        // pixelSnap - дефолт

// Мир (Unity TextMeshPro/TextMesh): цифры урона, имена, таблички.
auto* w = Instantiate<GameObject>()->AddComponent<TextRenderer>();
w->font = font; w->text = "-12"; w->fontSize = 0.5f;   // мировые единицы на baseSize
w->color = Color::Red();                        // Center/Middle вокруг позиции объекта
// Renderer: sortingLayer/sortingOrder/renderLayer, позиция/поворот/масштаб объекта.
```
- `Assets::LoadFont` загружает атласы спрайтов шрифта (`LoadSpriteAtlas`, путь от папки
  шрифта) и привязывает их (`Font::BindAtlas`); их спрайты сразу в реестре
  (`GetSprite("HudSprites/coin")`). Атласа нет в паке / размер текстуры не тот, под
  который шрифт пёкся - `LoadFont` возвращает nullptr + ошибка в логе. Preload манифеста
  делает то же. `Font::Create` атласы не грузит (`BindAtlas` вручную).
- **Пиксельный шрифт чёткий при любом масштабе экрана** (`pixelSnap`, дефолт true):
  масштаб глифа округляется до ЦЕЛОГО числа пикселей экрана на пиксель шрифта
  (fontSize 8/16/24 у шрифта с baseSize 8 - точно; остальные - к ближайшему чёткому,
  минимум 1:1), глифы встают на пиксельную сетку - буквы не "плывут" при движении
  объекта/камеры на доли пикселя. UI - по масштабу Canvas (дробный CanvasScaler ок);
  мир - по ортокамере (TextRenderer без поворота, камера без поворота, равномерный
  масштаб; иначе - без привязки). `SetRenderResolution` (640x360 и т.п.) - сетка
  внутреннего разрешения. Пиксельный = `IsPixel()`: свои пиксели с `filter nearest`
  (без своих - все атласы с `filter nearest`).
- Кернинг применяется всегда (масштабируется с размером). Нет глифа - символ
  пропускается, кернинговая пара рвётся.
- `<b>` у bitmap - глиф повторяется со сдвигом на 1 пиксель шрифта (+1 к advance);
  у SDF - SDF-weight.
- Вёрстка общая: `UI::LayoutText(font, lines, settings, quads)` (`UI/Text/TextLayout.h`) -
  выравнивание (Middle центрирует видимый блок: строки без интервала после
  последней), кернинг, bold, привязка (`unitsPerPixel` + `pixelOrigin`), `page` квада.
- TextRenderer v1: SDF-текст в мире лежит в плоскости z = 0 и поворачивается только
  вокруг Z (bitmap - полный поворот объекта). Рисуется в общем отсортированном
  проходе (RenderContext медиирует sprite/line/SDF-text батчи - painter-порядок со
  спрайтами сохраняется).
- Dynamic-шрифт (TTF растеризуется в игре по мере надобности - чат, имена игроков,
  иероглифы) - пока НЕТ: все глифы запекаются заранее.

**SDF в шейдере** (`SDF_Text.shader`, EMBED в движок): атлас хранит signed
distance, `0.5` = кромка. Фрагмент: `alpha = smoothstep(edge - w, edge + w, d)`
где `w = fwidth(d) + _Smooth`. Чёткий край при любом масштабе fontSize.

**`<b>` через per-vertex SDF-weight (TMP-style):** `VertexSDFText` имеет
дополнительный `weight` атрибут, который сдвигает порог: `edge = 0.5 - weight`.
`weight > 0` → больше пикселей считаются "внутри" → глиф толще. Без отдельного
bold-fontа, корректная толщина пропорциональна разрешению.

**`<i>` через CPU-shear top vertices:** `SDFTextBatch::Draw` сдвигает верхние
вершины quad'а на `italicSkew` (≈ tan(15°) × height). Цена - никакой.

```
Fire2DFontc --asset <file.font> --output <out.fnt> [--depfile <path>] [--verbose]
# печатает: [sdf|bitmap: TTF + 1 sheet + 2 atlases + 1 image] N glyphs, K kerning pairs,
#           own atlas WxH R8|RGBA + atlas <путь> WxH (shared) ..., pixel, base B px
```

### Rich-text теги (включается флагом `Text::richText`)

| Тег | Эффект |
|---|---|
| `<color=#RGB>` / `</color>` | 3/6/8 hex, LIFO-стек |
| `<size=N>` / `<size=+N>` / `</size>` | абсолютный / относительный pixel size |
| `<b>` / `</b>` | SDF: per-vertex SDF-weight; bitmap: глиф + сдвиг на 1 px шрифта |
| `<i>` / `</i>` | shear top vertices |
| `<br>` | перевод строки |

Парсер: `Fire2D::UI::ParseStyledText` (см. `UI/Text/RichText.h`). Невалидные
теги попадают в текст дословно.

### Архитектура

`Canvas` минимален - только camera/scaler/tree walk. Не знает про конкретные
Image/Text. Видит общий базовый класс `Graphic`:

```cpp
class Graphic : public Component {
public:
    virtual void Render(RectTransform& rt, GraphicContext& ctx) = 0;
};
```

`GraphicContext` медиирует два батча, как `RenderContext` в мире: `ctx.Sprites()`
(Image, растровый текст) и `ctx.Text()` (SDF-текст, VertexSDFText); `HasSprites()` /
`HasText()` - есть ли батч. Переключение вида батча авто-флашит другой, поэтому
порядок отрисовки = порядок обхода дерева (painter-order): картинка после текста
перекрывает его, текст после картинки - поверх, смена шрифта посреди канваса
(новая текстура = флаш SDF-батча) не уводит текст под картинки. Батч берётся
непосредственно перед Draw (не кэшируй указатель между Graphic'ами).
Image/Text реализуют `Render()`, всё логика построения меша внутри них.
Тест: RenderTests `Text/CanvasSdf`.

Это аналог Unity uGUI `Graphic` base class - Canvas просто оркеструет, а
каждый UI-элемент сам отвечает за свою отрисовку.

### EventSystem + Button (Unity-style pointer events)

`Fire2D::UI::EventSystem` - GameObject, который каждый кадр опрашивает мышь и
диспатчит указательные события. Создаётся `Instantiate<UI::EventSystem>()` в
сцене. Без него UI рендерится, но ни на что не реагирует.

Любой Component может имплементировать `IPointerHandler`:
```cpp
class IPointerHandler {
    virtual void OnPointerEnter() {}
    virtual void OnPointerExit()  {}
    virtual void OnPointerDown()  {}
    virtual void OnPointerUp()    {}
    virtual void OnPointerClick() {} // down + up на одном target (включая hitSlop)
};
```

**Hit-test pipeline:**
1. `EventSystem::OnUpdate` берёт `Input::MousePosition` (screen px, Y-down)
2. Через `Scene::FindObjectsOfType<Canvas>()` собирает все Canvas'ы, сортирует
   по `sortOrder` (выше = приоритетнее)
3. Для каждого Canvas: `ScreenToCanvas()` инвертирует CanvasScaler →
   canvas-pixel point. `HitTest()` сначала ищет верхний реальный `GetRect()`;
   если попадания нет - выбирает ближайший визуальный rect среди `GetHitRect()`
   с hitSlop (при равенстве - порядок рендера)
4. По смене hovered: dispatch Exit на старый + Enter на новый
5. На press: down → hovered, запоминаем pressTarget
6. На release: up → pressTarget; click → только если up на том же target'е.
   Для touch дополнительно: Canceled не считается click, а движение за
   `EventSystem::touchTapSlop` (screen px) превращает tap в жест перемещения.
   Позиция начала жеста сохраняется даже при press+move+release в одном poll'е.

**Selectable** (UI/Selectable.h) - базовый интерактивный Component с
state-machine (Normal/Hover/Pressed/Disabled) и автоматическим color-tint'ом
на `targetGraphic` (опционально). Аналог Unity Selectable.

**Button** (UI/Button.h) - `Selectable + std::function<void()> onClick`. В
UiDemo есть кнопка "Reset scaler" - пример полного цикла.

**Навигация с геймпада и клавиатуры** (Unity StandaloneInputModule). У EventSystem
свой набор действий "UI" (`es->Actions()`): Navigate (стрелки, крестовина, левый стик),
Submit (Enter, Confirm), Cancel (Escape, Cancel) - переназначаются как любые действия.
```cpp
es->SetSelected(resumeButton);          // что выбрано при открытии меню
es->firstSelected = resumeButton;       // или: выбрать первым движением / Submit
es->onCancel = [] { CloseMenu(); };     // "назад"
es->moveRepeatDelay = 0.4f; es->moveRepeatRate = 0.1f;   // удержание повторяет шаг
es->Move(MoveDirection::Down); es->Submit(); es->Cancel();  // то же программно
```
- Сосед: `Selectable::navigation` (`UI/Navigation.h`): `Automatic` (ближайший по
  направлению в том же Canvas, оценка Unity dot/dist^2), `Horizontal`/`Vertical`,
  `Explicit` (`selectOnUp/Down/Left/Right` - `WeakRef<Selectable>`: уничтоженный сосед -
  пусто), `None`. `FindSelectableOnUp()` и т.п., `Selectable::AllSelectables()`. Неактивные
  и `interactable=false` пропускаются.
- События выбранному: `OnSubmit()` (Button - onClick, Toggle - переключить), `OnMove(dir)`
  (Slider / Scrollbar вдоль своей оси меняют значение на `navigationStep` и съедают
  шаг, поперёк - выделение уходит), `OnCancel()`.
- Выделение видно: `selectedColor` по умолчанию = hoverColor (раньше = normal).
- Ничего не выбрано -> первое движение / Submit выбирает `firstSelected` или верхний
  левый Selectable сцены.
- Выбранный, наведённый, нажатый объект и `firstSelected` (`WeakRef<GameObject>`) - слабые
  ссылки: уничтоженный объект просто перестаёт быть выбранным (`Selected() == nullptr`).
- **HARD BREAK (2026-11)**: `EventSystem::firstSelected` и `Navigation::selectOn*` (а также
  `SkinnedMeshRenderer::bones` / `rootBone`, `SpringBone::colliders` / `ignore`) -
  `WeakRef<...>` вместо голых указателей. Присваивание (`= button`) и `if (x)` / `x->` /
  `x == ptr` работают как раньше; голый указатель - `x.Get()`.

### Scene helpers

- `scene.FindObjectsOfType<T>()` - Unity-style, dynamic_cast по всем m_Objects
- `scene.GetRootGameObjects()` - все объекты без parent'а

### Ограничения

- Нет Layout Groups (Horizontal/Vertical/Grid)
- Нет Slider/Toggle/Scrollbar/Dropdown
- Нет World-Space Canvas (только Screen-Space Overlay)
- `sortOrder` сейчас сортирует только в EventSystem hit-test'е, а не в рендере
  (рендер всех Canvas'ов в порядке Instantiate)
- Нет sprite атласа для UI
- Нет CanvasScaler в режиме `Constant Physical Size` (DPI-based, для mobile)
- Text: нет word-wrap, нет underline/strikethrough, нет inline `<sprite>` (иконки -
  цветными глифами листа шрифта, см. "Шрифты и текст")
- EventSystem: мышь + навигация клавиатурой/геймпадом; touch - TBD

---

## Типичные ловушки

### Конструктор GameObject

**НЕ** вызывай `GetScene()` / `Instantiate` / `Destroy` в конструкторе - `m_Scene` там ещё nullptr. Используй `OnInit()` - там он уже установлен.

### Raycast попадает в себя

Луч стартует внутри своего коллайдера → `RayCircle` возвращает точку выхода. Варианты:
- `Raycast<Enemy>` - type-filter
- `origin = myPos + dir * myRadius` - offset

### Циркулярные зависимости классов в демо

Если `Player::OnUpdate` использует `Physics::Raycast<Enemy>`, а Enemy определён после Player - вынеси `OnUpdate` out-of-line (декларация в классе, определение после Enemy).

### PATH перед сборкой

`export PATH="/c/msys64/ucrt64/bin:$PATH"` - иначе g++ молча падает.

### Clear color (фон экрана)

Фон НЕ на сцене (Scene::clearColor удалён, Unity-parity) и НЕ через
`Application::SetClearColor` (тоже удалено). Экран чистится цветом ГЛАВНОЙ
камеры: `cam->backgroundColor = {...};` (Unity Camera.backgroundColor) на той
камере, что вызывает `MakeMain()`. `cam->clearFlags` (SolidColor/Depth/Nothing)
задаёт стратегию. Нет камеры → Black. Единый путь с target-камерами (RT).

### Rect::Intersects включает edge-touching

`<`/`>` в сравнениях → два AABB с `a.Right() == b.Left()` считаются пересекающимися.
В `OverlapSolidTiles` это означает, что тайл, которого игрок только касается
гранью, тоже попадает в результат. Если резолвишь коллизию - проверяй
`overlap > EPS` на ОБЕИХ осях, иначе получишь ложный push в углах.
`Tilemap::MoveAABB` уже это учитывает.

### Jitter движения при FixedUpdate + SmoothDamp-камера

50 Гц physics vs 60/144 Гц render → позиция рисуется не на каждом кадре по-новому.
Для платформеров - двигай объекты в `OnUpdate` (variable dt, clamp до 0.05s),
а не в `OnFixedUpdate`. Камера в `OnLateUpdate` - гарантированно после всех
OnUpdate. Классический Unity-паттерн. `OnFixedUpdate` оставь для физики
с силами/пружинами (там детерминизм нужен).

### Tilemap перекрывает спрайты

`Fire2D::Tilemap` ставит свой `TilemapRenderer` в Unity Background queue 1000
(opaque-bucket до спрайтов default-3000) - тайлмап рисуется ПЕРВЫМ, под
персонажами автоматически. Чтобы наоборот положить тайлмап ПОВЕРХ, подними
queue/sortingLayer на `TilemapRenderer`.

### IsKeyPressed - fast tap на низком FPS

Input latch в движке решает проблему: GLFW может доставить press+release в
одном `PollEvents()`. Старый state-diff (`now && !prev`) терял такой tap.
Текущая реализация - event-latch: callback защёлкивает флаг при press,
release не сбрасывает его. Очистка - в `BeginFrame` следующего кадра.
Гарантия: **0% потери нажатий на любом FPS**.

### Grounded мерцает на высоком FPS

`MoveAABB.grounded` = true только если Y-push случился (overlap > EPS).
На 500+ FPS gravity×dt² даёт delta < EPS → collision пропускается →
grounded мерцает. Решение: **ground stick** - когда grounded и не прыгаем,
velocity.y = -2 (не gravity×dt). Гарантирует overlap >> EPS.

```cpp
if (grounded && velocity.y <= 0) velocity.y = -2.0f; // ground stick
```

### FPS-зависимая высота прыжка (Euler vs Verlet)

Semi-implicit Euler (`v -= g*dt; pos += v*dt`) даёт `pos += v*dt - g*dt²`.
Накапливается ошибка `-0.5*g*dt` на кадр - апекс прыжка ЗАВИСИТ от FPS
(30fps: 1.83м, 144fps: 1.97м, истинный: 2.0м). Решение: **Velocity Verlet**:

```cpp
Vec2 delta{ v.x * dt, v.y * dt - 0.5f * g * dt * dt };
v.y -= g * dt;
```

Апекс точно v₀²/(2g) на **любом** FPS.

### Jump buffer + coyote time (канонические паттерны)

- **Jump buffer 120мс**: нажатие Space запоминается, если приземлишься в окне - прыжок сработает.
- **Coyote time 100мс**: grounded "запоминается" после схода с края - можно прыгнуть в воздухе.

```cpp
if (IsKeyPressed(Key::Space)) jumpBuffer = 0.12f;
jumpBuffer -= dt;
if (grounded) coyoteTimer = 0.10f; else coyoteTimer -= dt;
if (jumpBuffer > 0 && coyoteTimer > 0) { Jump(); jumpBuffer = coyoteTimer = 0; }
```

### Швы в ячеистом шуме шейдера (капли, звёзды, Ворони)

Эффект по ячейкам с перебором соседей (`for x, y in -1..1: id = cell + (x, y)`): одна
ячейка считается из разных пикселей через разных соседей. Float-хеш с дробной добавкой
(`Hash(id + 3.7)`) после раскрутки цикла компилятор сворачивает по-разному (`k + 4.7`
против `(k + 1) + 3.7` - разный последний бит), а хеш хаотичный - ячейка по разные
стороны границы получает разные значения, узор рвётся ровными линиями. Хешировать
ЦЕЛЫЙ номер ячейки целочисленно (`int2(floor(p))`, uint-перемешивание; разные значения
одной ячейки - разным `stream`, а не добавкой к координате) и гасить вклад раньше
расстояния, за которым кончаются учтённые соседи. Пример - `CellRandom` / `RippleLayer`
в WetStreet.shader шоукейса.

### Atlas bleeding (белые полоски на тайлах)

При движении камеры UV иногда округляются в соседний texel атласа из-за
floating-point. Решение - half-texel inset: сужаем UV на 0.5 пикселя
внутрь с каждой стороны. `Tileset::DefineFromGrid` делает это автоматически.
Если делаешь UV вручную - применяй inset сам.

---

## Текущий статус

### Реализовано

- CMake + Emscripten + native (MinGW UCRT64 GCC 15.2)
- GLFW + OpenGL ES 3.0 / WebGL2
- RHI: Buffer, Texture, Shader, Pipeline (GLES3)
- Graphics: BaseCamera, Texture, Shader, Material, Mesh, SpriteBatch, Primitives
- Input: клавиатура, мышь, геймпады (см. ниже)
- **Компонентная система**: Component с OnAttach/OnStart/OnFixedUpdate/OnUpdate/OnLateUpdate (per-component lifecycle, как у GameObject), SpriteRenderer, Camera; несколько компонентов одного типа на объекте (порядок добавления), запрет второго - `using DisallowMultipleComponent = T` (Unity [DisallowMultipleComponent])
- **SpriteRenderer.material (Unity-style кастом-материал на спрайте)**: `sr->material` (shared_ptr<Material>, default null → встроенный Sprite-шейдер, поведение не меняется). SpriteBatch уважает как flush-key (texture + occluder + material) - спрайт с кастом-материалом = отдельный draw call. Стандартный sprite vertex-layout (pos/uv/color), движковые built-in'ы (u_ViewProj/u_Time/...) + текстура спрайта в `_MainTex` (engine-driven каждый кадр); `a_Pos` = world-позиция (батч строит world-space quad'ы, 2D fast-path) - VS прокидывает варьингом для world.y-эффектов. premul-override применяется только к built-in пути (кастом сам рулит blend). Material::SetPostFxOccluder тоже метит спрайт occluder'ом (унифицировано с Mesh). Демо: `demos/SpriteMaterialDemo` (SpriteWave.shader)
- **Scene как сущность**: OnLoad/OnUnload, `Application::LoadScene(unique_ptr)` (фон экрана - на камере: `Camera::backgroundColor`, не на Scene)
- **Transform иерархия**: Unity-style local/world API (`localPosition` + `position()/SetPosition()`), каскадный Destroy
- **Math**: Vec2/3/4, Mat3/4, Quat, Transform2D, Rect, **Mathf**, **Vec2 Unity-API**
- **AssetManager**: weak-ref кэш текстур/AudioClip/SoundFont, Assets:: глобальный доступ
- **Физика**: Collider/CircleCollider/BoxCollider, PhysicsWorld (uniform-grid broadphase, auto cell size), `OnTrigger*`, `Raycast/RaycastAll`, `Raycast<T>/RaycastAll<T>`, `OverlapCircle/Box`, `RaycastHit::As<T>()`, `RaycastWhere` (с предикатом)
- **Audio**: AudioEngine на miniaudio, AudioClip (Unity-style: PCM16/моно, петля, load types DecompressOnLoad/CompressedInMemory/Streaming; создаётся из `IO::AudioClipData` - .fsnd или WAV/OGG/MP3/FLAC, либо procedural), OneShotVoice (transport loop/pause/seek, pitch, фейды, декодер сжатого клипа на голос, sinc-ресемплинг), AudioPlayParams (разброс pitch/громкости, задержка/PlayScheduled по DspTime, старт со смещения, фейд-ин, лимит экземпляров со вытеснением, кулдаун), pitch шины (slow-mo), SoundFont на TinySoundFont (live NoteOn/NoteOff, SF3), MidiTrack на TinyMidiLoader, AudioBus (шины). **Запечённый звук `.fsnd`** (Fire2DSoundc: PCM16/QOA/Vorbis-как-есть, mono/trim/resample/normalize, петля из WAV smpl / Ogg LOOPSTART; fire2d_add_assets + `.meta`; кук в памяти `IO::CookSound` - для редакторов). **Spatial audio** (docs/AudioSpatial.md): AudioListener + AudioSource-компонент (Unity-parity) + 2D/3D-спатиализация (equal-power пан + затухание + mono-downmix + gain-ramp, ISpatializer-seam под HRTF) + PlayClipAtPoint/StopAll + AudioHandle (управление конкретным one-shot'ом - выше Unity)
- **Tilemap**: chunked sparse хранение + batched рендер + Tileset с TileBehavior (per-tile логика через наследование), `Tilemap::MoveAABB`/`MoveCapsule` - kinematic movement с axis-by-axis resolve, internal-edge filtering и edge-touch epsilon. **TilemapCollider** - представление тайлов в PhysicsWorld через ICompositeCollider (per-tile contact manifolds). **TileShape slopes** (45° + 22.5° пары) - контакт-генерация с наклонными нормалями, surface-aware edge filtering (стык склон|плато без фантомов), floor snap для спуска (`KinematicBody2D::floorSnapLength`). **Floor normal + maxFloorAngle**: `GetFloorNormal()/GetFloorAngle()` (настоящая нормаль опоры), `maxFloorAngle` (Godot floor_max_angle - круче лимита тело сползает). **Grid-DDA Raycast**: `Tilemap::RaycastGrid` (Amanatides-Woo, box + slope-клинья) - тайлы видны Physics::Raycast/RaycastAll через ICompositeCollider::RaycastNearest. **Ceiling/steep тайлы**: своды пещер (solid выше кромки, скольжение головой, верх свода - пол) + 63.4° slide-зоны (solid-интервалы граней через TileShape_EdgeSolidInterval - все фильтры швов category-aware). **Rigidbody2D vs tilemap**: Step narrowphase собирает пары динамических тел с composite (Circle через capsule-путь, Box/Polygon через `CollectConvexContacts` - per-tile SAT manifold с фильтром швов) - мячи катятся по склонам, ящики лежат/скользят, OnCollision* фаерятся. **One-way (jump-through) платформы**: `TileDef::oneWay` - solid только сверху (приземление/стояние авто по `oneWayRefBottom`, проход снизу/с боков, прозрачны для рейкастов); drop-through через `KinematicBody2D::DropThroughOneWay()` (таймер) + ручной `ignoreOneWay`
- **CapsuleCollider + SweepCapsule**: vertical pill для platformer-персонажей - corner-climb, стабильное стояние на краю уступа (floor-вертикализация), sub-stepping против tunneling'а, jam-detection, ground probe (Unity isGrounded parity). KinematicBody2D авто-dispatch'ит shape → SweepCapsule/SweepAABB, единый PhysicsWorld путь (tilemap поле удалено)
- **Lifecycle hooks**: OnInit (Awake) / OnStart / OnFixedUpdate / OnUpdate / OnLateUpdate (Unity-parity) / OnDestroy / OnTrigger*. Рендер - **только** через Renderer-subclass и AddComponent (legacy `OnRender`/`OnPreRender` УДАЛЕНЫ из GameObject).
- **Debug draw + LineRenderer**: `LineBatch` (линии как thin-quads, one draw call), `Debug::DrawLine/Box/OBB/Circle/Ray/Arrow/Cross` (immediate-mode overlay из любого кода), `LineRenderer` компонент для persistent линий
- **Input latch**: `IsKeyPressed/Released` через event-latch (не state-diff) - не теряет fast-tap на низком FPS
- **Геймпады (этапы 1-2)**: слоты `Gamepad` (8, постоянные объекты, возврат в свой слот), позиционные кнопки + подписи по модели, семейство/модель/связь/бэкенд, deadzone, защёлки, гироскоп/акселерометр (+ `GyroDelta` интеграл), тачпад, батарея, вибрация с длительностью, лайтбар, индикатор игрока, события подключения, `ConnectVirtualGamepad`. Бэкенды: свои HID-драйверы (Windows: SetupAPI/hid.dll/CM_Register_Notification; **DualSense/Edge** USB+BT с калибровкой, CRC, адаптивными триггерами, светодиодом Mute), XInput (динамически), GLFW (остальное). Демо InputDemo
- **Действия (Input Actions)**: `InputActionMap` / `InputAction` (Button / Axis / Vector2), привязки к любым устройствам (одиночные, оси A/D, векторы WASD), объединение по наибольшей величине, защёлки, Enable/Disable, устройства набора (локальный мультиплеер), текущая схема + подсказки (`DisplayName`, `ControlDisplayName`, `ControlIconId`), переназначение `InputRebind` (наборы молчат, пока ждёт), сохранение `Save/LoadOverrides`. Навигация UI с геймпада/клавиатуры: EventSystem (Navigate/Submit/Cancel, повтор при удержании), `Selectable::navigation` + `FindSelectable`, OnSubmit/OnMove/OnCancel (Button, Toggle, Slider, Scrollbar). Демо ActionsDemo
- **Полная shader-система** (см. [docs/Shaders.md](docs/Shaders.md)) - `.shader` файлы на HLSL, offline-компилятор `Fire2DShaderc` (glslang + SPIRV-Cross). Multi-target (GLSL ES 3.00, MSL, HLSL, raw SPIR-V), multi_compile keywords, multi-pass, `#include`, hot-reload (subprocess shaderc + mutating reload), global keywords, vertex layout reflection, MSAA RT, post-processing. Built-in переменные (`u_ViewProj/u_View/u_Projection/u_InvViewProj/u_CameraPos/u_Time/u_DeltaTime/u_Resolution/u_SinTime/u_CosTime`). CMake `fire2d_add_shader()` с `MODE EMBED|EXTERNAL`. Material с typed setters (SetColor/SetMatrix/SetBool), property defaults автоматом, texture options (Filter/Wrap/Mips), compile errors с правильным file:line через `#line` директивы. **Binary v9** (`kShaderBinaryVersion`): добавление `u_InvViewProj` (EngineConstants 288→352)
- **Post-processing (game-level fullscreen)**: `Graphics::PostProcessStack` (ping-pong RT A/B + temp-пул + scheduling) + `Application::AddPostEffect(mat)` → `MaterialEffect*` / `PostProcess()` / `ClearPostEffects()`. `PostEffect` база (multi-pass через `PostProcessContext::AcquireTemp/Blit`, `source()/sceneColor()/destination()`). Активные эффекты форсят scene→RT независимо от linear-toggle; интермедиаты RGBA16F (linear, нет banding) / RGBA8_SRGB fallback (`DeviceFeature::ColorRenderableFloat`) / RGBA8 (gamma); единый OETF на present (из `isLinear`). Built-in `u_InvViewProj` (screen→world) + `BaseCamera::InverseViewProjection()`. Пост-шейдеры: passthrough VS + `PostFx.hlsli` (`PostUvToWorld`). Auto-clear стека при смене сцены. **Occluder mask**: per-draw флаг (`SpriteRenderer/Sprite::excludeFromPostFx`, `Material::SetPostFxOccluder`, low-level `Graphics::OccluderStencilWrite()`) исключает помеченные draw'ы из эффекта - пишут stencil-бит в scene-проходе (fixed-function, любой шейдер/layout без правок), движок резолвит в R8 (`PostFxMask`, shared depth-stencil RB) и биндит пост-шейдерам как `_PostFxMask` (дефолт "black" = эффект везде; bind по имени - no-op для шейдеров без него; ABI не менялся). Решает "вода поверх блоков" + рефракцию-фона + тинт игрока одной фичей. Демо: WaterDemo (headline; M = A/B mask), PostFxDemo (мигрирован). См. секцию "Post-processing" выше
- **UI**: `Canvas` (GameObject + CanvasScaler: ConstantPixelSize, ScaleWithScreenSize × {MatchWidthOrHeight log-blend, Expand, Shrink}), `RectTransform` (Unity-style anchors/pivot/sizeDelta/anchoredPosition), `Math::ITransform` интерфейс. `Graphic` базовый Component + `GraphicContext` (медиирует батчи картинок и SDF-текста - painter-порядок обхода дерева; Canvas не знает про конкретные UI-элементы). `Image` (texture + color + uvRect). `Text` (UTF-8, multi-line, rich-text парсер). Resize-aware каждый кадр. Демо `demos/UiDemo/`
- **Шрифты и текст**: offline `.font` → `tools/Fire2DFontc` → `.fnt` v3. Два типа (первая строка `type`): **sdf** (TTF/OTF, поле расстояний) и **bitmap** - источники в любом сочетании: TTF, BMFont, **листы глифов** (пиксель-арт шрифт из спрайтов: несколько grid на лист, chars, baseline, glyph rect, пропорциональный/моноширинный), отдельные картинки (`glyph "c" image`) - копируются в свой атлас; **атласы спрайтов** (`atlas "x.spriteatlas" { grid / glyph sprite }`) - без копии пикселей: глифы рисуются текстурой атласа (страницы шрифта: 0 - свой атлас, 1..N - атласы; батчинг со спрайтами; атлас собирается в туле общей библиотекой `Fire2DAtlasBuild`). Проверка директив по типу с подсказками, кернинг (TTF/BMFont/ручной `kern`), `case_fallback` (+кернинг алиасов), авто mono (серый рисунок - R8, тонируемый) / keep (цветной - RGBA), атлас по размеру, depfile, ошибки с номером строки. Runtime: `Font::Type()` / IsPixel / IsColored / Kerning / `PageTexture(page)` / `BindAtlas` (AssetManager::LoadFont сам грузит атласы шрифта), пиксельные шрифты - Nearest + целый масштаб + привязка к пиксельной сетке (UI Canvas и ортокамера; `pixelSnap`), растровый bold. Общая вёрстка `UI::LayoutText` для UI `Text` и мирового **`TextRenderer`** (Renderer: цифры урона/имена; SDF через RenderContext text-батч). SDF_Text.shader - per-vertex `weight` (bold) + shear (italic). Rich-text `<b>/<i>/<color>/<size>/<br>`. `.spriteatlas` `filter nearest|linear`. Демо FontDemo/UiDemo; тесты FontCook (EngineTests) + Text/* (RenderTests, вкл. Text/AtlasFont - гибрид из трёх страниц)
- **UI EventSystem + Button (Unity-style)**: `IPointerHandler` интерфейс (Enter/Exit/Down/Up/Click), `EventSystem` GameObject опрашивает мышь и диспатчит через `Canvas::HitTest` + `Canvas::ScreenToCanvas` (инверсия CanvasScaler). `Selectable` базовый Component с state-machine (Normal/Selected/Hover/Pressed/Disabled) и автоматическим color-tint на targetGraphic. `Button : Selectable` + `std::function<void()> onClick`. EventSystem держит exclusive **Selected** state - последний кликнутый Selectable. `Scene::FindObjectsOfType<T>()` и `GetRootGameObjects()`. `Component::OnUpdate/OnLateUpdate` lifecycle hooks
- **UI Toggle/Slider/Scrollbar**: `Toggle` (checkbox + checkmark Graphic + onValueChanged), `Slider` (min/max/value + handle + drag через Component::OnUpdate, horizontal/vertical), `Scrollbar` (value/size 0..1 + auto-sized handle thumb, drag-grab-offset). Все базируются на Selectable
- **UI Layout Groups + ContentSizeFitter**: `HorizontalLayoutGroup`/`VerticalLayoutGroup`/`GridLayoutGroup` (GameObject'ы, раскладывают детей в OnLateUpdate, hash-based dirty tracking). `ILayoutElement` интерфейс (PreferredSize). `ContentSizeFitter` Component сам подсасывает к lifecycle через Component::OnLateUpdate, читает ILayoutElement, пишет в RectTransform.sizeDelta. **LayoutGroup НИЧЕГО НЕ ЗНАЕТ про ContentSizeFitter** - чистая инверсия зависимости
- **3D-модели + освещение (этап 1 3D)**: тул Fire2DMeshc (glTF/GLB через cgltf, FBX + OBJ через ufbx → `.fmesh`: запечённая иерархия, оси/единицы → Y-up/метры, сабмеши по материалам, нормали, UV top-down, текстуры вшитые/ссылкой, depfile) + `fire2d_add_mesh(es)`/`fire2d_add_assets`; `VertexLit`, `Mesh` сабмеши + `Math::Bounds`, `Assets::LoadMesh/LoadModel` (`Graphics::Model` + `IO::ModelMaterial`; данные - `IO::ModelData`), `MeshRenderer.materials` (sharedMaterials) + `SetModel`/`Bounds`; `Light` (Directional/Point/Spot, 1/d^2 + range, конус) + `Scene::renderSettings` (ambient Trilight/Flat) → UBO `LightConstants` (b3); built-in `SimpleLit` (metallic/smoothness/specular, нормированный Blinn-Phong, ALPHA_TEST, авто-`INSTANCING_ON` в DrawMeshInstanced); инжект GetLight/SampleAmbient/Lighting*/ObjectToWorldNormal/GetWorldSpaceViewDir; `u_CameraPos` стал float3 (layout тот же); `Primitives::LitCube/LitSphere/LitPlane`; manifest `model`. Демо `demos/ModelDemo`
- **Сжатие - свой LZ4** (`IO::Compression::Lz4`, без сторонних библиотек): блоки и стандартные кадры `.lz4`, уровни Fast/High/Max, распаковка ~3.7 ГБ/с строго в границах буферов, `IO::XxHash32`; `Fire2DCompression` линкуют движок (PUBLIC, для игр), Fire2DPackc и программы без движка; вшитая lz4 удалена
- **Язык и тема ОС + Localization**: `Platform::GetSystemLanguage/GetSystemLocale/GetSystemTheme` (Windows - язык отображения + AppsUseLightTheme; Linux - язык из окружения; web/Android/macOS - Unsupported), `Localization::Language` (все ISO 639-1 + Filipino + ChineseSimplified/Traditional, PortugueseBrazil, SpanishLatinAmerica; коды, английские имена и самоназвания по CLDR, BaseLanguage), `Locale::Parse` (BCP 47 + POSIX)
- **Скинированные модели**: `.fmesh` v2 (скелет, веса, шейпкеи, второй UV), Fire2DMeshc из FBX (кости арматуры, сверка позы привязки, фильтры `include`/`exclude`/`exclude_shape`, UDIM `uv_discard`, перенос весов одежды `weights_from`), `SkinnedMeshRenderer` (Unity: bones-объекты, `SetBlendShapeWeight` 0..100, CPU LBS раз за кадр, меш позы для трассировки), `Graphics::Skeleton` / `BoneWeight` / `BlendShape`, `Mesh::SetIndices` / CPU-копии, `Time::FrameCount`; сабмеши по очереди материала
- **Вторичная анимация**: `SpringBone` (модель PhysBone/DynamicBone - значения из Unity как есть: momentum/pull/stiffness-предел/immobile по родителю/гравитация/предел угла, поза от анимации без накопления изгибов, кривые угла и радиуса по цепи, ветвление и ignore) + `SpringBoneCollider` (шар/капсула как у PhysBone: центр, поворот, полная высота); `Quat::FromToRotation`; `Animation::CubicBezier`, `Animation::HumanBodyBones` (имена Unity)
- **Трассировка лучей (DXR)**: `.raytrace` (HLSL raygen/miss/closest-hit/any-hit) -> Fire2DShaderc -> `.frt` (DXIL-библиотека + отражение, payload из RDAT); RHI: ускоряющие структуры, конвейер с таблицей шейдеров, `DispatchRays`, storage-текстуры/буферы; `Graphics::RayTracingShader` (параметры по имени, Unity RayTracingShader) + `RayTracingAccelerationStructure` (BLAS-кэш по сабмешам, данные сцены для `GetHitSurface`) + `AddRayTracingInstances(scene)`; запасной путь без DXR; демо RayTracingDemo, RenderTests `RayTracing/*`
- **Direct3D 12** (бэкенд по умолчанию на Windows, откат на GL): свой D3D12-бэкенд RHI (кольцо загрузки, кэш PSO, корневая сигнатура b0-b3 + таблицы t/s, отложенное освобождение, swapchain flip-model), DXIL-цель Fire2DShaderc через вшитый DXC, экранные UV-хелперы (`ClipToScreenUV` / `ScreenToTargetUV`), выбор бэкенда с откатом (`FIRE2D_RHI_BACKENDS`, `FIRE2D_RHI`); RenderTests 238/238 и все демо на D3D12
- **JSON - `IO::Serialization::Json`** (свой, без сторонних библиотек): `Value` (точные int64/uint64, порядок ключей, хеш-индекс с 16 ключей, чтение без исключений и вставок), строгий разбор RFC 8259 + JSONC (без рекурсии, проверка UTF-8, строка/столбец ошибки), запись (отступы, sortKeys, escapeUnicode), JSON Pointer + Merge Patch, структуры через `FIRE2D_JSON` / `_NAMED` / `_ENUM` (все стандартные контейнеры + типы движка, ошибки с путём, requireAll / rejectUnknown, политика имён snake/camel/Pascal), `SaveFile` (атомарно, опционально LZ4) / `LoadFile`, `Assets::LoadJson`; библиотека `Fire2DSerialization`
- **Плоское отражение**: `PlanarReflection` (камера-двойник под плоскостью, косая проекция, поза в `Camera::onPreRender`, текстура материалам), `BaseCamera::worldToCameraOverride` / `CalculateObliqueMatrix` / `IsMirrored`, `Mat4::Reflection`, RHI `SetInvertCulling` (GL + D3D12)
- **Объёмный туман**: `Graphics::VolumetricFog` (эффект стека: марш лучей с плотностью слоя/клубов/ветра, свет всех источников с фазой Хеньи-Гринстейна и тенями - каждый на своём отрезке луча (сфера + конус spot), ореол ярких мест цепочкой bloom с порогом, сборка с учётом глубины), `Light::volumetricIntensity`
- **Профайлер кадра**: `FrameProfiler` + `FIRE2D_PROFILE_SCOPE` / `FIRE2D_PROFILE_CPU_SCOPE`, `FIRE2D_PROFILE=N` - таблица CPU/GPU по этапам кадра (тени, камеры, проходы, эффекты стека); GPU-метки `IRenderDevice::BeginGpuTimer/EndGpuTimer/ReadGpuTimings` (D3D12 query heap, GL `EXT_disjoint_timer_query`), `DeviceFeature::GpuTimestamps`
- **Блики в объективе**: компонент `LensFlare` + `LensFlareData` (Glow/Ring/Polygon/Streak/Starburst), `LensFlareRenderer` после пост-обработки до bloom, закрытость по глубине кадра, spot - только в конусе
- **Анализ звука**: `Audio::GetOutputData` / `GetSpectrumData` (отвод итогового микса без блокировок, своё БПФ radix-2, окна Unity `FFTWindow`)
- **PBR - встроенный Lit (URP Lit)**: модель `LightingPBR` (GGX, BRDF URP, отражение окружения
  от ambient), хук непрямого света `Lighting<Имя>_GI`, карты metallic-roughness (ORM) /
  occlusion / emission; `.fmesh` v3 (карты и флаг PBR), Fire2DMeshc из glTF и FBX,
  `LoadModel` - Lit для PBR-материалов, карты в sRGB / linear по роли; SimpleLit - карта эмиссии
- **Шейдеры освещения как в URP**: общий вход `FragmentLit` (`SurfaceData` / `InputData`,
  модель `LightingStandard`), своя модель на источник `#pragma lighting Name`, pass'ы с тегом
  `LightMode` (ShadowCaster / DepthNormals рисует сам шейдер, иначе встроенный), keyword'ы
  по pass'ам, `.fgs` v14; SimpleLit и шейдеры шоукейса (здания, toon аватара) - на `FragmentLit`;
  встроенные 3D-шейдеры - SimpleLit + Unlit (как URP: оба VertexLit, MeshRenderer и instancing),
  `Primitives::LitQuad`; Standard / Mesh / `Primitives::Cube` удалены
- **Action<Args...> - делегаты как в C#** (`Core/Action.h`): функции, методы объектов, лямбды;
  `+=` / `-=` / вызов / `= nullptr`, снятие во время вызова не вызывает снятых, методы
  уничтоженных объектов сцены не вызываются
- **WeakRef<T> + флаг жизни объектов** (`Core/WeakRef.h`, `ObjectLifetime`): ссылка, пустая
  после Destroy() и после освобождения памяти; на нём Action, твины (Sequence - kill при
  уничтоженном объекте tween'а), EventSystem / Navigation
- **Карты нормалей**: `VertexLit.tangent` (64 B), свой MikkTSpace (`IO::ComputeMikkTangents`,
  `MeshData::RecalculateTangents`; угол в угол с Blender), Fire2DMeshc (тангенты при импорте,
  glTF normalTexture + scale, FBX NormalMap), `.fmesh` v4, `_BumpMap`/`_BumpScale`/`_NORMALMAP`
  у Lit и SimpleLit, хелперы `ObjectToWorldTangent`/`CreateTangentToWorld`/
  `TransformTangentToWorld`/`UnpackNormalScale`; шаг вершины - у буфера меша (`IBuffer::Stride`)
- **Volume-система (Unity HDRP/URP)**: `Volume` (глобальный / коробка / шар, priority, weight,
  blendDistance, слой), `VolumeProfile` override'ов (`VolumeComponent` + `VolumeParameter<T>`,
  свои - тоже), `VolumeStack` камеры (`VolumeManager::Evaluate` перед кадром экранной камеры),
  override'ы движка AmbientOcclusion, VolumetricFog, Bloom, Tonemapping, ColorAdjustments;
  свои пост-эффекты читают свои override'ы (`ctx.volumes()`, `IsActive(stack)`)
- **Экранный AO (SSAO как в URP)**: override `AmbientOcclusion` объёмов, проход глубины и нормалей
  до opaque (`Render::DepthNormalsPass`, `Renderer::RenderDepthNormals`, `BuiltinShaders::DepthNormals`),
  GTAO в половинном разрешении + размытие и повышение с учётом глубины
  (`Graphics::AmbientOcclusionRenderer`), `GetAmbientOcclusion` в шейдерах (ambient + доля
  прямого), SimpleLit; GL + D3D12
- **HDR + финальная обработка**: `Camera::allowHDR` (scene RT RGBA16F), override'ы объёмов Tonemapping / ColorAdjustments / Bloom (тонмапперы Khronos Neutral / ACES / AgX, postExposure, contrast, saturation, colorFilter, bloom с порогом/Карис/13-tap/scatter); как URP: цвет и тонмаппер запекаются в LUT (`ColorGradingLutRenderer`), финальный проход `FinalPost` на keyword'ах только применяет; копии - отдельный `Blit`; `HDRColor` (цвет + стопы, `Material::SetColor`); CPU-эталон `Tonemap`/`GradeColor`; GL + D3D12
- **Тени**: каскадная карта теней направленного света (`Render::ShadowPass` до камер кадра; 1/2/4 каскада в атласе, сферы срезов с привязкой к текселям - без дрожания; Hard/Soft PCF, гашение у shadowDistance), `Light::shadows/shadowStrength/shadowBias/shadowNormalBias`, `Renderer::shadowCastingMode/receiveShadows`, отбрасывают MeshRenderer/SkinnedMeshRenderer встроенным `ShadowCaster` (cull по материалу, ALPHA_TEST), принимают освещаемые шейдеры через `Light.shadowAttenuation`; RHI `depthCompare`, `Graphics::SetGlobalTexture`; GL + D3D12
- **Сжатие текстур BC7 / BC6H** (свои кодировщики, `Fire2DTextureCodec`): `.ftex` v2 с блоками, `.meta` `compression` (+ per-platform) / `quality`, auto по целевой платформе (`fire2d_target_platform`, windows/linux - BC7, `.hdr` - BC6H), порядок строк блоков под основной бэкенд, RHI `PixelFormat::BC7/BC7_SRGB/BC6H` (D3D12 + GL bptc), распаковка на CPU при отсутствии формата / другом порядке строк; аватар шоукейса - видеопамять 632 -> 158 МБ
- **Frustum culling**: `Math::Plane` / `Math::Frustum` (из ViewProjection, обе конвенции глубины), `BaseCamera::ViewFrustum()` + `frustumCulling`, контракт `Renderer::WorldBounds()` → `std::optional<Math::Bounds>` (поза отрисовки; nullopt = не отсекать), отсечение в `Scene::Render` для каждой камеры + `Scene::LastRenderStats()`; точные границы всех встроенных рендереров (общие углы спрайта с батчем, miter-вынос линий, тесселированные фигуры, повёрнутый/курсивный текст); карта индексов объектов вместо O(N²) поиска при сортировке

### Не реализовано

- 3D (этапы 2-3): автобатчинг MeshRenderer'ов (Phase X), skybox (hook в clearFlags), тени point/spot, анимационные клипы / GPU-скиннинг, 3D-физика твёрдых тел, воксели (Phase 3)
- **Rigidbody + collision response** (пока только триггеры, нет физ-отклика)
- Layer masks / collision matrix
- Raycast broadphase для ОБЫЧНЫХ колайдеров - Raycast/RaycastAll по ним всё ещё O(N) (тайлы уже grid-DDA)
- UI Phase 4: Layout Groups (Horizontal/Vertical/Grid), Slider/Toggle/Scrollbar/Dropdown, World-Space Canvas, sprite атлас для UI, `Canvas::sortOrder` в рендере, word-wrap, `<u>`/`<s>`/`<sprite>` теги, touch в EventSystem
- Tween / Animation
- Input: драйверы DS4 / Switch Pro / Joy-Con (этап 3), Linux hidraw / macOS IOKit / Switch libnx, web Gamepad API (сенсоры/вибрация), ввод текста / захват курсора, touch в EventSystem
- Частицы как компонент (ParticleSystem)
- `Scene::LoadFromFile` - парсер JSON/binary (сейчас заглушка)
- Box2D (когда нужна полная физика)
- Audio (Phase-2): доплер / spread, фильтры на голос (low/high-pass), лимитер мастера, лимит/виртуализация голосов движка, HRTF/surround, DSP-эффекты (reverb/filter), Streaming с диска (сейчас - сжатый .fsnd в RAM), Vorbis-энкодер в Fire2DSoundc, SF2→SF3-запекание, .soundcue (вариации), sample-accurate MIDI dispatch. (.fsnd, pitch + AudioPlayParams, 2D/3D-spatial любых клипов, шины/ducking, AudioHandle, AudioStream + Resampler - СДЕЛАНО)
- Tilemap: произвольные углы склонов / steep-ceiling (floor 45/22.5/63.4 и ceiling 45/22.5 есть), rotated/animated tiles, Tiled JSON loader
- Шейдеры (мелочи): SubShader fallback по device caps, Material parameter blocks (для inspector'а), shader compile cache по hash, `.hlsli` deps в CMake build dependency graph
