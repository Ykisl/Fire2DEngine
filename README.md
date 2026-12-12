<p align="center">
  <img src="docs/images/logo.png" width="128" alt="Fire2D logo">
</p>

<h1 align="center">Fire2D</h1>

<p align="center">
  A C++20 game engine for 2D games, with a Unity-style API,<br>
  its own asset pipeline and a growing 3D side.
</p>

<p align="center">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white">
  <img alt="OpenGL ES 3.0 / WebGL2" src="https://img.shields.io/badge/OpenGL%20ES%203.0-WebGL2-5586A4?logo=opengl&logoColor=white">
  <img alt="Platforms" src="https://img.shields.io/badge/platforms-Windows%20%7C%20Web%20%7C%20Android-informational">
  <img alt="CMake + Ninja" src="https://img.shields.io/badge/build-CMake%20%2B%20Ninja-064F8C?logo=cmake&logoColor=white">
  <img alt="Offline build" src="https://img.shields.io/badge/dependencies-all%20vendored-success">
  <a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/license-MIT-yellow"></a>
</p>

<p align="center">
  <img src="docs/images/model.png" width="32%" alt="3D models and lights">
  <img src="docs/images/water.png" width="32%" alt="Post-processing water">
  <img src="docs/images/fonts.png" width="32%" alt="SDF and pixel fonts">
  <br>
  <img src="docs/images/tilemap.png" width="32%" alt="Tilemap platformer">
  <img src="docs/images/shapes.png" width="32%" alt="Vector shapes">
  <img src="docs/images/sprites3d.png" width="32%" alt="Sprites under a perspective camera">
</p>

---

## Highlights

- **Familiar shape.** `Scene` → `GameObject` → components, `transform`, `OnStart` / `OnUpdate` / `OnLateUpdate`, `Instantiate`, `Destroy`. If you have used Unity, you already know your way around.
- **Rendering.** Direct3D 12 on Windows and OpenGL ES 3.0 / WebGL2 behind a thin RHI, with automatic fallback (D3D12, then the native GL driver, then ANGLE). Sorted opaque and transparent passes, sprite batching, GPU instancing, render textures, depth texture, post-processing stack, linear color pipeline.
- **Shaders.** HLSL `.shader` files with properties, keywords and passes, compiled offline for every target. Hot reload included.
- **2D toolbox.** Sprites and atlases, tilemaps with slopes and one-way platforms, particles with sub-emitters, vector shapes and lines, sprite animation with an Animator state machine, DOTween-style tweens.
- **Flint physics.** Circle, box, capsule and polygon colliders; rigidbodies with friction and CCD; `KinematicBody2D` for characters; raycasts, overlaps and sweeps; tilemap colliders.
- **UI.** Canvas with anchors and a CanvasScaler, buttons, toggles, sliders, scrollbars, layout groups, keyboard and gamepad navigation. SDF and pixel-perfect bitmap fonts with rich text, in the UI and in the world.
- **Input.** Keyboard, mouse and gamepads through our own HID drivers (DualSense: adaptive triggers, gyro, touchpad, light bar), XInput and a generic fallback. Input actions with rebinding and device-aware button prompts.
- **Audio.** Mixer buses, 2D/3D spatial sources, pitch, fades and voice limits, SF2 soundfont synth with MIDI playback, baked `.fsnd` sounds (QOA / Vorbis).
- **3D, stage 1.** glTF / FBX / OBJ import, lit materials, directional, point and spot lights.
- **Hardware ray tracing.** DXR on Direct3D 12: ray generation, miss and hit shaders written in plain HLSL (`.raytrace`), scenes built from your mesh renderers, shadows and reflections in a few dozen lines. Games keep a raster fallback where ray tracing is not available.
- **Asset pipeline.** Drop files into `assets/` and the build cooks them (textures, atlases, fonts, sounds, models, shaders) into a single `.fres` bundle. At runtime, loading is mostly a copy into memory.
- **Data and saves.** JSON with struct mapping in one macro (`FIRE2D_JSON`), errors that point at the exact field, atomic save files, LZ4 compression. Our own code, usable from games and tools alike.
- **Self-contained.** Every dependency is vendored in the repo. No package manager, no downloads during the build: it works offline.

## Getting started

### Requirements

- Windows 10 or 11.
- One of the two toolchains, with CMake 3.24+ and Ninja:
  - [MSYS2](https://www.msys2.org/) with the **UCRT64** toolchain (GCC 15). In the MSYS2 shell:
    ```bash
    pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
    ```
  - or **Visual Studio 2022** with the *Desktop development with C++* workload (MSVC, CMake and Ninja are included).
- A GPU driver with OpenGL ES 3.0 support (most desktop drivers have it). For machines without it, games can ship the bundled ANGLE, see [docs/RendererBackends.md](docs/RendererBackends.md).
- Optional: [Emscripten](https://emscripten.org/) for the web build.
- Optional Android build: Android SDK with a platform and build-tools, NDK, and a JDK (for the debug signing key). Set `ANDROID_NDK_HOME` to the NDK directory containing `build/cmake/android.toolchain.cmake`.

### Build

```bash
git clone https://github.com/Ykisl/Fire2DEngine.git Fire2D
cd Fire2D

export PATH="/c/msys64/ucrt64/bin:$PATH"   # PowerShell: $env:Path = "C:\msys64\ucrt64\bin;$env:Path"
cmake --preset windows-mingw
cmake --build build/windows-mingw
```

With Visual Studio, open the folder in VS Code (CMake Tools) or Visual Studio and pick the `windows-msvc` preset, or build from the *x64 Native Tools Command Prompt*:

```bat
cmake --preset windows-msvc
cmake --build --preset windows-msvc
```

The first build also compiles the offline tools (shader compiler, asset cookers), so it takes a few minutes. After that, builds are incremental.

> [!IMPORTANT]
> **Put `C:\msys64\ucrt64\bin` first on `PATH`.** If another MinGW comes first (Git for Windows, Strawberry Perl, an old toolchain), `g++` fails silently: exit code 1 and no message. It is a DLL conflict, not a code error.

> [!TIP]
> **Keep the clone path short**, for example `C:\dev\Fire2D`. The vendored shader compiler has deep object-file paths, and a deep folder can hit the Windows 260-character path limit (`opening dependency file ... No such file or directory`).

| Preset | What it builds |
|---|---|
| `windows-mingw` | Debug, the everyday preset |
| `windows-mingw-release` | Release, no console window |
| `windows-mingw-shared` | Engine as a DLL |
| `windows-msvc` | Debug with Visual Studio (MSVC) |
| `windows-msvc-release` | Release with Visual Studio, no console window |
| `web-emscripten` | WebGL2 build, needs the `EMSDK` environment variable |
| `android-arm64` | Android `arm64-v8a`, NativeActivity + EGL/GLES3 |
| `android-x86_64` | The same build for an x86_64 emulator |

### Android (initial vertical slice)

Build the Windows host tools once, then configure the Android build. On Windows with the standard local SDK installation:

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
cmake --preset windows-mingw
cmake --build --preset windows-mingw

export ANDROID_NDK_HOME="$LOCALAPPDATA/Android/Sdk/ndk/<installed-version>"
cmake --preset android-arm64
cmake --build --preset android-arm64 --target DemoTriangle_apk
```

The signed debug APK is `build/android-arm64/bin/Triangle.apk`. Install and start it with:

```bash
adb install -r build/android-arm64/bin/Triangle.apk
adb shell am start -n com.fire2d.triangle/android.app.NativeActivity
```

`ANDROID_HOME` / `ANDROID_SDK_ROOT` or the standard `%LOCALAPPDATA%\Android\Sdk` location are detected automatically; otherwise set `FIRE2D_ANDROID_SDK_ROOT`. Packaging uses `aapt2`, `aapt`, `zipalign` and `apksigner` directly, without Gradle.

`Triangle` and `UiDemo` are enabled on Android. The backend supports NativeActivity lifecycle, EGL surface recreation and multi-touch input. The primary touch also drives `MousePosition` and the left `MouseButton`, so the existing UI works without touch-specific code. `.fres` bundles are automatically included in APK assets and read through `AAssetManager`. Refresh-rate detection and non-GLFW gamepads are still future work.

Code-only Java plugins can be added with `PLUGIN_SOURCES` and `PLUGIN_CLASSES` in `fire2d_add_android_apk`. The host includes `Fire2DActivity`, lifecycle forwarding, JNI helpers and a main-thread C++ message channel. AAR/Maven dependencies and manifest merging require a future Gradle packaging backend.

#### Android lifecycle

Override these hooks in `Application` or `Behaviour`. The engine calls the application first, then active, enabled behaviours on the game thread. An attached behaviour may receive events before its first `OnStart`.

```cpp
void OnApplicationPause(bool paused) override {
    if (paused) SaveProgress();
}
void OnApplicationFocus(bool focused) override {
    if (!focused) CancelDrag();
}
void OnLowMemory() override { ReleaseUnusedCpuCaches(); }
```

`Application::IsPaused()` and `IsFocused()` reflect the new state inside the callbacks. Focus changes alone do not pause simulation. On Android, a pause, stop or surface loss suspends the loop. The engine resumes once the activity and EGL surface are both ready. Frame timing excludes the wait. Keep callbacks short and avoid GPU work while suspended, including in memory callbacks.

Both activities forward native low-memory notifications. For Android trim-memory signals, use `fire2d_add_android_apk(TARGET Game PACKAGE_NAME com.example.game JAVA_HOST)` or include Java plugins. This selects `com.fire2d.engine.Fire2DActivity` and packages the Java host with JDK and D8. Hiding the UI alone does not trigger `OnLowMemory()`.

To check the callbacks with `UiDemo.apk` installed, run the following and watch `adb logcat -s Fire2D` in a second terminal. The demo logs pause and resume once each. The memory warning should arrive while paused.

```bash
adb shell am start -n com.fire2d.uidemo/com.fire2d.engine.Fire2DActivity
adb shell input keyevent KEYCODE_HOME
adb shell am send-trim-memory com.fire2d.uidemo COMPLETE
adb shell am start -n com.fire2d.uidemo/com.fire2d.engine.Fire2DActivity
```

### Run the demos

Demos load their `.fres` bundle from the working directory, so start them from `bin/`:

```bash
cd build/windows-mingw/bin   # or build/windows-msvc/bin
./TilemapDemo.exe
```

| Demo | What it shows |
|---|---|
| `SceneDemo` | Scenes, hierarchy, triggers, raycasts, switching scenes |
| `TilemapDemo` | Mini platformer: tilemap, slopes, spikes, springs, coins |
| `KinematicDemo` | Character controller on a hand-built level |
| `PhysicsDemo` | Rigidbodies; click to spawn balls and boxes |
| `ParticlesDemo` | Particle systems with sub-emitters |
| `ShapesDemo` | Vector shapes, strokes, Bezier and Catmull-Rom curves |
| `UiDemo` | Canvas, anchors, scaler modes, buttons |
| `FontDemo` | SDF and pixel fonts, text in the world |
| `ActionsDemo` | Input actions, rebinding, menu navigation with a gamepad |
| `InputDemo` | Everything a gamepad reports, plus rumble, LEDs and adaptive triggers |
| `AudioDemo` | Sounds, soundfont synth, MIDI |
| `WaterDemo` | Post-processing: world-space water |
| `ModelDemo` | 3D models and lights |
| `InstancingDemo` | About 5,000 cubes in 5 draw calls |

All demos live in [demos/](demos/); each one is a single `Main.cpp`.

### Run the tests

```bash
cd build/windows-mingw/bin
./EngineTests.exe && ./PhysicsTests.exe && ./RenderTests.exe
```

The exit code is the number of failed checks. `EngineTests` and `PhysicsTests` are headless. `RenderTests` opens a hidden window with a real GL context (and skips itself when there is none).

## Your first game

Add the engine to your project as a submodule:

```
MyGame/
├── CMakeLists.txt
├── assets/
│   └── player.png
├── external/
│   └── Fire2D/        # git submodule add https://github.com/Ykisl/Fire2DEngine.git external/Fire2D
└── src/
    └── Main.cpp
```

**CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyGame LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MINGW)
    add_link_options(-static)            # the .exe runs without MSYS2 DLLs
endif()

# Only the engine and its asset tools, no demos or tests.
set(FIRE2D_BUILD_DEMOS   OFF CACHE BOOL "" FORCE)
set(FIRE2D_BUILD_SANDBOX OFF CACHE BOOL "" FORCE)
set(FIRE2D_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
add_subdirectory(external/Fire2D)

add_executable(MyGame src/Main.cpp)
target_link_libraries(MyGame PRIVATE Fire2D::Engine)
fire2d_setup_target(MyGame)                          # -> build/bin/MyGame/MyGame.exe
fire2d_add_render_runtime(TARGET MyGame)             # ANGLE DLLs next to the .exe (fallback)

fire2d_add_assets(TARGET MyGame SOURCE_DIR assets)   # cooks png, ogg, .font, .gltf, ...
fire2d_add_pack(TARGET MyGame)                       # -> build/bin/MyGame/MyGame.fres
```

**src/Main.cpp**

```cpp
#include <Fire2D/Fire2D.h>

using namespace Fire2D;
using namespace Fire2D::Math;
using namespace Fire2D::Input;

class Player : public GameObject {
public:
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = Assets::LoadTexture("fres://player");   // assets/player.png
    }

    void OnUpdate(float dt) override {
        transform.SetPosition(Vec2(transform.position()) + m_Move.Vector() * 6.0f * dt);
        if (m_Jump.IsPressed())   // squash: there and back
            Animation::Tween::Scale(*this, { 1.3f, 0.7f }, 0.1f).SetLoops(2, Animation::TweenLoopType::Yoyo);
    }

private:
    // One action, every device: keyboard and any gamepad.
    InputActionMap m_Actions{ "Player" };
    InputAction&   m_Move = m_Actions.AddVector2("Move")
                                .BindVector(Key::W, Key::S, Key::A, Key::D)
                                .Bind(GamepadControl::LeftStick);
    InputAction&   m_Jump = m_Actions.AddButton("Jump")
                                .Bind(Key::Space)
                                .Bind(GamepadButton::South);
};

class GameScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Camera::CreateOrthographic(*this, 10.0f);   // 10 world units tall
        cam->backgroundColor = Color::Hex(0x1B1F2AFF);
        Instantiate<Player>();
    }
    void OnUnload() override {}
};

class Game : public Application {
public:
    Game() : Application({ "My Game", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres(DataPath() + "/MyGame.fres");   // .fres next to the .exe
        LoadScene(std::make_unique<GameScene>());
    }
};

int main() {
    Game game;
    game.Run();
}
```

Build it the same way as the engine (`cmake -S . -B build -G Ninja`, then `cmake --build build`) and run `build/bin/MyGame/MyGame.exe`. Move with WASD or the left stick, squash with Space or the bottom face button.

## Repository layout

```
Fire2D/
├── fire2dengine/        the engine library
│   ├── include/Fire2D/  public headers: Core, Scene, Graphics, Physics, Tilemap,
│   │                    UI, Input, Audio, Math, IO, RHI, ...
│   ├── src/             implementation, including platform backends and HID drivers
│   └── external/        vendored GLFW, ANGLE
├── tools/               offline cookers: Fire2DShaderc, Fire2DPackc, Fire2DTexc,
│                        Fire2DFontc, Fire2DAtlasc, Fire2DSoundc, Fire2DMeshc, ...
├── cmake/               fire2d_add_assets, fire2d_add_pack and the other helpers
├── demos/               one folder per demo
├── tests/               EngineTests, PhysicsTests, RenderTests, CMakeTests
├── sandbox/             empty starting point for experiments
├── docs/                deep dives (shaders, spatial audio, renderer backends)
└── web/                 HTML shell for the web build
```

## Documentation

- [CLAUDE.md](CLAUDE.md) is the full API reference: every subsystem with code examples, pitfalls and current status. It is named that way because AI coding assistants load it automatically, but it is written for people too.
- [docs/Shaders.md](docs/Shaders.md) covers the `.shader` format, keywords, built-in variables and the offline compiler.
- [docs/AudioSpatial.md](docs/AudioSpatial.md) covers listeners, sources and 3D audio.
- [docs/RendererBackends.md](docs/RendererBackends.md) covers GL context providers (native and ANGLE) and diagnostics.

The reference docs and most code comments are currently in **Russian**. The API itself is plain English and follows Unity naming, so the headers in `fire2dengine/include/Fire2D/` are a good place to start.

## Contributing

1. Build, run the demos, run the three test suites. Everything should be green before you start.
2. Make your change in the style of the surrounding code: Unity-like naming (`OnUpdate`, `GetComponent`, `transform`), small focused classes.
3. Add or update tests and run all three suites again.
4. If you changed a public API, update [CLAUDE.md](CLAUDE.md) in the same commit.
5. Open a pull request with a commit message in the repo's style: `Area: what changed` (for example `Tilemap: one-way platforms`).

House rules:

- **One type per file.** Each class, struct and enum gets its own header. Split a `.cpp` once it grows past about 500 lines.
- **No compatibility shims.** The engine is still in active development. When an API changes, change it everywhere (demos and tests included) instead of keeping the old one around.
- **No new external dependencies without a discussion.** Anything that does get added is vendored into the repo, so the build stays offline. Small, focused code of our own is preferred over large libraries.
- **No third-party tool names in the engine API.** The engine provides building blocks; integrations (debug UIs, profilers) belong in projects.

Adding a demo: create `demos/MyDemo/src/Main.cpp` and `demos/MyDemo/CMakeLists.txt` (copy them from `demos/SceneDemo/`), then add `add_subdirectory(demos/MyDemo)` to the root `CMakeLists.txt`.

## License

Fire2D is released under the [MIT License](LICENSE): use it in free or commercial, open or closed games, as long as the copyright notice stays with the engine's code. Contributions are accepted under the same license. Vendored third-party libraries keep their own (all permissive) licenses, listed in [CREDITS.md](CREDITS.md).

## Credits

Fire2D is designed and written by **[Ykisl](https://github.com/Ykisl)**. See [CREDITS.md](CREDITS.md) for AI assistance and the vendored third-party libraries with their licenses.
