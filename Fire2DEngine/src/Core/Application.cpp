#include "Fire2D/Core/Application.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/Physics/PhysicsWorld.h"

#include <GLFW/glfw3.h>

#include <cmath>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

namespace Fire2D {

Application::Application(const WindowDesc& desc)
    : m_PendingDesc(desc) {
    // Никакая infrastructure не создаётся в constructor'е. Дано пользователю
    // override'ить OnPreInit(WindowDesc&) и поменять settings — Window/RHI
    // создаются позже в Run() → InitInfrastructure().
}

void Application::InitInfrastructure() {
    if (m_InfraReady) return;

    m_Window = std::make_unique<Window>(m_PendingDesc);
    m_Device = RHI::CreateDevice();
    m_Scene  = std::make_unique<Scene>();

    if (!m_Device->Initialize(Window::GLProcLoader())) {
        FIRE2D_ERROR("Render device initialization failed");
    }

    Graphics::SetCurrentDevice(m_Device.get());
    Assets::SetCurrent(&m_Assets);

    // Звуковой движок — старт до сцены, чтобы OnLoad мог использовать Audio.
    if (!m_Audio.Init()) {
        FIRE2D_WARN("AudioEngine init failed — звук будет недоступен");
    }
    Audio::SetCurrent(&m_Audio);

    m_Scene->m_App = this;
    Physics::SetCurrent(&m_Scene->GetPhysics());

    m_Window->SetResizeCallback([this](uint32_t, uint32_t) {
        if (!m_Rendering) RenderOnly();
    });

    FIRE2D_INFO("Fire2D Application initialized");
    // RHI-provided time source — на backend'ах с accurate present timestamps
    // (D3D11/Vulkan/GLX Linux) даёт display-anchored время, на fallback'ах
    // (текущий GLES3 Windows) — std::chrono::steady_clock. См. IRenderDevice::
    // GetTime / HasAccuratePresentTime для capability quering.
    m_LastTime = m_Device->GetTime();
    m_InfraReady = true;
}

Application::~Application() {
    if (m_InfraReady) OnShutdown();
    Animation::TweenManager::Instance().KillAll();
    if (m_Scene) m_Scene->Clear();
    m_Assets.Clear();
    if (m_InfraReady) m_Audio.Shutdown();
    Audio::SetCurrent(nullptr);
    Physics::SetCurrent(nullptr);
    Assets::SetCurrent(nullptr);
    Graphics::SetMainCamera(nullptr);
    Graphics::SetCurrentDevice(nullptr);
    if (m_Device) m_Device->Shutdown();
}

void Application::LoadScene(std::unique_ptr<Scene> scene) {
    m_PendingScene = std::move(scene);
}

void Application::ApplyPendingSceneSwap() {
    if (!m_PendingScene) return;

    // Tween'ы могут держать GameObject* из старой сцены — kill all
    // (включая onKill callback'и) до уничтожения сцены.
    Animation::TweenManager::Instance().KillAll();

    if (m_Scene) {
        m_Scene->OnUnload();
        m_Scene->Clear();
    }

    m_Scene         = std::move(m_PendingScene);
    m_Scene->m_App  = this;
    Physics::SetCurrent(&m_Scene->GetPhysics());
    m_Scene->OnLoad();
}

void Application::Frame() {
    // Очистить strong-refs на ассеты, загруженные в ПРЕДЫДУЩЕМ кадре.
    // Логика: всё что было загружено через Assets::LoadX в кадре N, живо
    // как минимум до начала кадра N+1 — у game-code'а full frame чтобы
    // сохранить shared_ptr куда-то постоянно. Защищает от weak-cache trap
    // (см. AssetManager::EndFrameKeepAlive).
    m_Assets.EndFrameKeepAlive();

    // Timing через RHI (см. IRenderDevice::GetTime). Сейчас на GLES3 это
    // wrapper над steady_clock — эквивалент glfwGetTime. Future backend'ы
    // могут отдать display-anchored present timestamp.
    double now = m_Device->GetTime();
    float dt = float(now - m_LastTime);
    m_LastTime = now;
    // Экспортируем raw dt как Time::DeltaTime() — Unity-equivalent для
    // game-code'а, который хочет читать dt без передачи через параметр.
    Time::SetDeltaTime(dt);
    // Передаём dt в GraphicsContext, чтобы Shader::Bind мог заполнить
    // u_DeltaTime в EngineConstants UBO.
    Graphics::SetFrameDeltaTime(dt);

    // Hot-reload шейдеров — дросселено внутри (полл раз в 0.5s), no-op
    // если EnableShaderHotReload не был вызван пользователем.
    m_Assets.TickHotReload();

    Input::detail::BeginFrame();
    Input::detail::PollGamepads();

    if (!m_Window->PollEvents()) {
        m_Running = false;
#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif
        return;
    }

    // Tween advance — раньше Scene::Update, чтобы tweened-значения
    // (position/color/etc) были актуальны на момент пользовательских OnUpdate.
    Animation::TweenManager::Instance().Tick(dt);

    // Фиксированный шаг — вызывает OnFixedUpdate у объектов 0..N раз за кадр.
    // Source of truth — Time::FixedDeltaTime() (Unity-style).
    const float fixedStep = Time::FixedDeltaTime();

    // dt-snap: если измеренный dt близок к целому числу fixedStep'ов, кормим
    // accumulator РОВНО этим числом. Стабилизирует leftover ≈ 0 при
    // physics_rate == render_rate, убирая alpha-дрейф от того, что реальный
    // monitor refresh не идеально совпадает с fixedStep (59.94 vs 60.000,
    // ±vsync slip). Game logic (Scene::Update, tweens) видит исходный dt —
    // snap'аем только то, что идёт в physics integrator.
    // Tol 2ms: > typical vsync jitter (±0.5ms), < явный hitch (5ms+) который
    // маскировать нельзя.
    float accumDt = dt;
    const float n = std::round(accumDt / fixedStep);
    if (n > 0.0f && std::abs(accumDt - n * fixedStep) < 0.002f) {
        accumDt = n * fixedStep;
    }
    // Экспортируем snapped dt как Time::SmoothDeltaTime для camera follow и
    // прочей variable-dt анимации, чувствительной к vsync jitter'у.
    Time::SetSmoothDeltaTime(accumDt);
    m_FixedAccum += accumDt;
    while (m_FixedAccum >= fixedStep) {
        m_Scene->FixedUpdate(fixedStep);
        m_FixedAccum -= fixedStep;
    }

    // Render-time interpolation alpha — доля следующего fixed step'а,
    // накопившаяся к моменту рендера. SpriteBatch и camera follow используют
    // для lerp(prev, cur, alpha) → плавное движение независимо от variance
    // compute-dt vs uniform vsync display rate (классическая Glenn Fiedler
    // "Fix Your Timestep!" interpolation).
    Graphics::SetRenderAlpha(m_FixedAccum / fixedStep);

    // Переменный шаг — вызывает OnUpdate у объектов один раз.
    m_Scene->Update(dt);

    RenderOnly();

    // Смена сцены — в конце кадра, после рендера.
    ApplyPendingSceneSwap();
}

void Application::RenderOnly() {
    if (m_Rendering) return;
    m_Rendering = true;

    if (auto* cam = Graphics::MainCamera()) {
        cam->SetViewport(m_Window->Width(), m_Window->Height());
    }

    RHI::Viewport vp{ 0, 0, (int)m_Window->Width(), (int)m_Window->Height() };
    m_Device->SetViewport(vp);
    m_Device->SetClearColor(m_Scene->clearColor);
    m_Device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

    // Сцена: SpriteBatch для SpriteRenderer'ов + OnRender для каждого объекта.
    m_Scene->Render();

    // Инфраструктурный оверлей (ImGui, debug) — Application-уровень.
    OnRender();

    m_Window->SwapBuffers();

    m_Rendering = false;
}

void Application::EmscriptenFrameThunk(void* self) {
    static_cast<Application*>(self)->Frame();
}

void  Application::SetFixedStep(float dt) { Time::SetFixedDeltaTime(dt); }
float Application::FixedStep() const      { return Time::FixedDeltaTime(); }

void Application::Run() {
    // 1. Пользовательский pre-init hook видит дефолтный WindowDesc и может
    //    его переписать (settings.ini / fullscreen toggle / etc).
    OnPreInit(m_PendingDesc);

    // 2. Создаём Window + RHI + Audio с финальным desc.
    InitInfrastructure();

    // 3. Сценовый init.
    OnInit();

    // Если OnInit вызвал LoadScene — применить сразу, до первого кадра.
    ApplyPendingSceneSwap();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(&Application::EmscriptenFrameThunk, this, 0, 1);
#else
    while (m_Running) Frame();
#endif
}

} // namespace Fire2D
