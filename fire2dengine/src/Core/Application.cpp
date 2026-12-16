#include "Fire2D/Core/Application.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Platform/PlatformPaths.h"
#include "Fire2D/Core/ProjectSettings.h"
#ifdef __ANDROID__
    #include "Fire2D/Platform/AndroidPlugins.h"
#endif
#include "GraphicsBootstrap.h"
#include "../Render/RenderHost.h"

#include <cstdlib>
#include <utility>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

namespace Fire2D {

Application::Application(const WindowDesc& desc)
    : m_PendingDesc(desc),
      m_RenderHost(std::make_unique<Render::RenderHost>([this] { OnRender(); })) {}

bool Application::InitInfrastructure() {
    if (m_InfraReady) return true;

    // App identity для persistentDataPath берётся из запечённых ProjectSettings
    // (company/product; дефолты DefaultCompany/App если проект их не подключил).
    // Ставим рано - до любого кода, который может запросить путь сейвов.
    Platform::SetAppIdentity(ProjectSettings::Company(), ProjectSettings::Product());
    FIRE2D_INFO("ProjectSettings: " + ProjectSettings::Company() + "/" +
                ProjectSettings::Product() + " v" + ProjectSettings::Version());
    FIRE2D_INFO("persistentDataPath: " + Platform::PersistentDataPath());

    // Точный кадровый тайминг: разрешение системного таймера + high-res
    // waitable timer (Windows). Платформенный фасад - детали и fallback'и в
    // src/Platform/PlatformTime_*.cpp, ожиданием управляет FramePacer.
    Platform::InitTiming();

    auto runtime = detail::CreateGraphicsRuntime(m_PendingDesc);
    m_GraphicsOutput = std::move(runtime.output);
    m_Device = std::move(runtime.device);
    if (!m_Device) {
        // Окно/устройство не создались ни одним бэкендом (нет GLES-провайдера,
        // RDP, нет ANGLE DLL, нет D3D12). Дальше идти нельзя.
        FIRE2D_ERROR("Application init aborted: no render backend could start");
        return false;
    }
    // Профиль кадра: FIRE2D_PROFILE=1 - отчёт каждые 120 кадров, =N - каждые N.
    if (const char* prof = std::getenv("FIRE2D_PROFILE"); prof && *prof && *prof != '0') {
        auto& p = FrameProfiler::Instance();
        if (const int n = std::atoi(prof); n > 1) p.reportInterval = n;
        p.SetEnabled(true);
        FIRE2D_INFO("Frame profiler on (FIRE2D_PROFILE): report every " +
                    std::to_string(p.reportInterval) + " frames");
    }

    m_Scene = std::make_unique<Scene>();

    Graphics::SetCurrentDevice(m_Device.get());
    Assets::SetCurrent(&m_Assets);

    // Звуковой движок - старт до сцены, чтобы OnLoad мог использовать Audio.
    if (!m_Audio.Init()) {
        FIRE2D_WARN("AudioEngine init failed - звук будет недоступен");
    }
    Audio::SetCurrent(&m_Audio);

    m_Scene->m_App = this;
    Physics::SetCurrent(&m_Scene->GetPhysics());

    if (auto* output = GetWindowGraphicsOutput()) {
        output->SetResizeCallback([this](uint32_t, uint32_t) {
            if (!m_Rendering && !IsPaused() && m_GraphicsOutput->IsValid()) RenderOnly();
        });
    }

    // Геймпады: свои HID-драйверы (потоки устройств), XInput, GLFW.
    Input::detail::InitGamepads();

    FIRE2D_INFO("Fire2D Application initialized");
    m_FramePacer.Initialize(m_GraphicsOutput->RefreshRate(), m_PendingDesc.targetFps);
    m_InfraReady = true;
#ifdef __ANDROID__
    Platform::detail::SetAndroidApplication(this);
#endif
    return true;
}

Application::~Application() {
#ifdef __ANDROID__
    Platform::detail::SetAndroidApplication(nullptr);
#endif
    // Run() уже позвал OnShutdown при выходе из цикла; из деструктора виртуальный
    // вызов дошёл бы только до базового (пустого) OnShutdown.
    if (m_InfraReady && !m_ShutdownCalled) OnShutdown();
    // Вывод геймпадов - к виду подключения (вибрация, триггеры, лайтбар,
    // индикатор), потоки устройств останавливаются.
    if (m_InfraReady) Input::detail::ShutdownGamepads();
    Animation::TweenManager::Instance().KillAll();
    if (m_Scene) m_Scene->Clear();
    m_Scenes.m_Pending.reset();
    m_Assets.Clear();
    if (m_InfraReady) m_Audio.Shutdown();
    Audio::SetCurrent(nullptr);
    Physics::SetCurrent(nullptr);
    Assets::SetCurrent(nullptr);
    Graphics::SetMainCamera(nullptr);
    m_RenderHost.reset();  // Освободить ресурсы рендера до Shutdown устройства.
    Graphics::SetCurrentDevice(nullptr);
    if (m_Device) m_Device->Shutdown();

    // Парный к Platform::InitTiming() (waitable timer + timeEndPeriod на
    // Windows). Идемпотентен - безопасно даже если InitTiming не вызывался.
    Platform::ShutdownTiming();
}

void Application::LoadScene(std::unique_ptr<Scene> scene) {
    m_Scenes.m_Pending = std::move(scene);
    m_Scenes.m_PendingIndex.reset();
}

void Application::ApplyPendingSceneSwap() {
    if (!m_Scenes.m_Pending) return;
    // Unload callbacks can request another scene for the following frame.
    auto next = std::move(m_Scenes.m_Pending);
    auto index = std::exchange(m_Scenes.m_PendingIndex, std::nullopt);

    // Tween'ы могут держать GameObject* из старой сцены - kill all
    // (включая onKill callback'и) до уничтожения сцены.
    Animation::TweenManager::Instance().KillAll();

    // Post-эффекты могут держать материалы/текстуры старой сцены - чистим стек
    // (дефолт; persistent кросс-сценовый стек - будущее расширение). Game-code
    // переустанавливает эффекты в новой Scene::OnLoad при необходимости.
    ClearPostEffects();

    if (m_Scene) {
        m_Scene->OnUnload();
        m_Scene->Clear();
    }

    m_Scene         = std::move(next);
    m_Scenes.m_Active = index;
    m_Scene->m_App  = this;
    Physics::SetCurrent(&m_Scene->GetPhysics());
    if (index && m_Scenes.m_Activate) m_Scenes.m_Activate(*m_Scene);
    m_Scene->OnLoad();
}

void Application::HandleApplicationEvent(ApplicationEvent event) {
    if (!m_Lifecycle.Accept(event)) return;
    detail::ApplicationLifecycle::Notify(*this, event);
    m_Scene->BehaviourMgr().NotifyApplicationEvent(event);
    // PollEvents блокировался в фоне. dt этого кадра уже измерен до паузы,
    // а следующий кадр должен отсчитываться от конца восстановления.
    if (event == ApplicationEvent::Resume)
        m_FramePacer.ResetClock(m_Device->GetTime());
}

void Application::Frame() {
    auto* window = GetWindowGraphicsOutput();
    m_FramePacer.WaitForFrame(window ? window->GetVsyncMode() : VsyncMode::Off,
                              window && window->IsFullscreen());
    m_Assets.EndFrameKeepAlive();
    const float dt = m_FramePacer.MeasureDeltaTime(m_Device->GetTime());
    Time::SetDeltaTime(dt);
    Time::SetFrameCount(Time::FrameCount() + 1);
    // Передаём dt в GraphicsContext, чтобы Shader::Bind мог заполнить
    // u_DeltaTime в EngineConstants UBO.
    Graphics::SetFrameDeltaTime(dt);

    // Hot-reload шейдеров - дросселено внутри (полл раз в 0.5s), no-op
    // если EnableShaderHotReload не был вызван пользователем.
    m_Assets.TickHotReload();

    Input::detail::BeginFrame();
    if (window && !window->PollEvents()) {
        Quit();
        return;
    }
    // Учитываем начальный фокус и платформы без событий во время PollEvents.
    if (window && window->IsFocused() != IsFocused())
        HandleApplicationEvent(IsFocused() ? ApplicationEvent::FocusLost : ApplicationEvent::FocusGained);
    m_Dispatcher.ExecutePending();

    // Геймпады - после событий graphics output (backend узнаёт о подключениях в PollEvents).
    Input::detail::UpdateGamepads(dt);
    Input::detail::UpdateActions(dt);

    // Tween advance - раньше Scene::Update, чтобы tweened-значения
    // (position/color/etc) были актуальны на момент пользовательских OnUpdate.
    Animation::TweenManager::Instance().Tick(dt);
    m_Audio.Update();   // ядра ресемплера, заказанные миксом (pitch шин)

    OnBeforeSceneUpdate();
    UpdateScene(dt);
    RenderOnly();

    // Окно создано скрытым: показываем, когда первый кадр уже нарисован, - без
    // пустого белого окна на время OnInit и загрузки сцены. Кадр выводится ещё
    // раз: Present в скрытое окно на части драйверов на экран не попадает.
    if (!m_GraphicsOutputShown) {
        m_GraphicsOutputShown = true;
        if (m_PendingDesc.visible) {
            if (auto* output = GetWindowGraphicsOutput()) output->Show();
            RenderOnly();
        }
    }

    // Смена сцены - в конце кадра, после рендера.
    ApplyPendingSceneSwap();
}

void Application::UpdateScene(float dt) {
    const float step = Time::FixedDeltaTime();
    Time::SetSmoothDeltaTime(m_FixedStep.Advance(dt, step, Time::MaximumDeltaTime()));

    FIRE2D_PROFILE_CPU_SCOPE("Update");
    while (m_FixedStep.ConsumeStep())
        m_Scene->FixedUpdate(step);
    Graphics::SetRenderAlpha(m_FixedStep.Alpha());
    m_Scene->Update(dt);
}

void Application::RenderOnly() {
    if (m_Rendering) return;     // resize re-entry guard - остаётся в Application
    m_Rendering = true;

    m_RenderHost->Render(*m_Scene, *m_Device, *m_GraphicsOutput);
    {
        // Кадр показывает graphics output или само устройство (swapchain D3D12).
        FIRE2D_PROFILE_CPU_SCOPE("Present (CPU, incl. vsync wait)");
        if (m_Device->OwnsSwapchain()) {
            const auto* output = GetWindowGraphicsOutput();
            m_Device->Present(output && output->GetVsyncMode() == VsyncMode::Hardware);
        } else {
            m_GraphicsOutput->SwapBuffers();
        }
    }
    FrameProfiler::Instance().EndFrame(m_Device.get());
    m_Rendering = false;
}

void Application::SetRenderResolution(uint32_t width, uint32_t height, Render::PresentScaling scaling) {
    m_RenderHost->SetRenderResolution({ width, height, scaling });
}

const Render::RenderResolution& Application::GetRenderResolution() const {
    return m_RenderHost->GetRenderResolution();
}

RHI::Viewport Application::PresentViewport() const {
    return m_RenderHost->PresentViewport();
}

Graphics::PostProcessStack& Application::PostProcess() {
    return m_RenderHost->PostProcess();
}

void Application::CaptureBackbuffer(std::function<void(const Graphics::PixelReadback&)> onCaptured) {
    m_RenderHost->CaptureBackbuffer(std::move(onCaptured));
}

void Application::EmscriptenFrameThunk(void* self) {
    static_cast<Application*>(self)->Frame();
}

void  Application::SetFixedStep(float dt) { Time::SetFixedDeltaTime(dt); }
float Application::FixedStep() const      { return Time::FixedDeltaTime(); }

// Пути файловой системы - тонкие обёртки над Fire2D::Platform (identity уже
// проставлена в InitInfrastructure из ProjectSettings).
const std::string& Application::PersistentDataPath() const { return Platform::PersistentDataPath(); }
const std::string& Application::DataPath() const           { return Platform::DataPath(); }
const std::string& Application::TemporaryCachePath() const { return Platform::TemporaryCachePath(); }

void Application::PostToMainThread(std::function<void()> task) {
    m_Dispatcher.Post(std::move(task));
}

void Application::SetTargetFps(int fps) {
    m_FramePacer.SetTargetFps(fps);
}

void Application::Quit() {
    if (!m_Running) return;
    m_Running = false;
#ifdef __EMSCRIPTEN__
    emscripten_cancel_main_loop();
#endif
}

bool Application::Run() {
    // 1. Пользовательский pre-init hook видит дефолтный WindowDesc и может
    //    его переписать (settings.ini / fullscreen toggle / etc).
    OnPreInit(m_PendingDesc);

    // 2. Создаём Window + RHI + Audio с финальным desc. Провал = нет GLES-
    //    контекста/девайса: дальше Frame() работать не может, выходим чисто
    //    (без обращения к несозданному graphics output).
    if (!InitInfrastructure()) {
        FIRE2D_ERROR("Application::Run aborted (infrastructure init failed)");
        return false;
    }

    // 3. Сценовый init.
    OnInit();

    // Если OnInit вызвал LoadScene - применить сразу, до первого кадра.
    ApplyPendingSceneSwap();

    if (auto* window = GetWindowGraphicsOutput()) {
        window->SetLifecycleCallback([this](ApplicationEvent event) {
            HandleApplicationEvent(event);
            return m_Running;
        });
        if (window->IsFocused()) HandleApplicationEvent(ApplicationEvent::FocusGained);
    }

    // Часы кадров - с первого кадра: время OnInit (загрузка) не попадает в dt
    // первого кадра (иначе он прогонял бы пачку fixed-step'ов за загрузку).
    m_FramePacer.ResetClock(m_Device->GetTime());

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(&Application::EmscriptenFrameThunk, this, 0, 1);
#else
    while (m_Running) Frame();
    // Пока наследник жив: OnShutdown из деструктора Application уже не доходит
    // до переопределения.
    if (m_InfraReady && !m_ShutdownCalled) {
        m_ShutdownCalled = true;
        OnShutdown();
    }
#endif
    return true;
}

} // namespace Fire2D
