#include "Fire2D/Core/Application.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Platform/PlatformPaths.h"
#include "Fire2D/Core/ProjectSettings.h"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <string>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

namespace Fire2D {

Application::Application(const WindowDesc& desc)
    : m_PendingDesc(desc) {
    // Никакая infrastructure не создаётся в constructor'е. Дано пользователю
    // override'ить OnPreInit(WindowDesc&) и поменять settings - Window/RHI
    // создаются позже в Run() → InitInfrastructure().
}

void Application::InitInfrastructure() {
    if (m_InfraReady) return;

    // App identity для persistentDataPath берётся из запечённых ProjectSettings
    // (company/product; дефолты DefaultCompany/App если проект их не подключил).
    // Ставим рано - до любого кода, который может запросить путь сейвов.
    Platform::SetAppIdentity(ProjectSettings::Company(), ProjectSettings::Product());
    FIRE2D_INFO("ProjectSettings: " + ProjectSettings::Company() + "/" +
                ProjectSettings::Product() + " v" + ProjectSettings::Version());
    FIRE2D_INFO("persistentDataPath: " + Platform::PersistentDataPath());

    // Точный кадровый тайминг: разрешение системного таймера + high-res
    // waitable timer (Windows). Платформенный фасад - детали и fallback'и в
    // src/Platform/PlatformTime_*.cpp; Application пейсер зовёт Platform::*.
    Platform::InitTiming();

    m_Window = std::make_unique<Window>(m_PendingDesc);
    m_Device = RHI::CreateDevice();
    m_Scene  = std::make_unique<Scene>();

    if (!m_Device->Initialize(Window::GLProcLoader())) {
        FIRE2D_ERROR("Render device initialization failed");
    }

    Graphics::SetCurrentDevice(m_Device.get());
    Assets::SetCurrent(&m_Assets);

    // Звуковой движок - старт до сцены, чтобы OnLoad мог использовать Audio.
    if (!m_Audio.Init()) {
        FIRE2D_WARN("AudioEngine init failed - звук будет недоступен");
    }
    Audio::SetCurrent(&m_Audio);

    m_Scene->m_App = this;
    Physics::SetCurrent(&m_Scene->GetPhysics());

    m_Window->SetResizeCallback([this](uint32_t, uint32_t) {
        if (!m_Rendering) RenderOnly();
    });

    FIRE2D_INFO("Fire2D Application initialized");
    // RHI-provided time source - на backend'ах с accurate present timestamps
    // (D3D11/Vulkan/GLX Linux) даёт display-anchored время, на fallback'ах
    // (текущий GLES3 Windows) - std::chrono::steady_clock. См. IRenderDevice::
    // GetTime / HasAccuratePresentTime для capability quering.
    m_AppStartTime    = m_Device->GetTime();
    m_TotalDtReturned = 0.0;

    // Frame cap из WindowDesc (0 = unlimited). Runtime через SetTargetFps.
    m_TargetFps    = m_PendingDesc.targetFps > 0 ? m_PendingDesc.targetFps : 0;
    m_FrameCapInit = false;

    // Detect refresh rate монитора для dt-snap. GLFW даёт primary monitor по
    // умолчанию; если monitor specified в desc - возьмём его. Refresh = 0
    // (некоторые Linux/VRR setups) → snap disabled, raw dt forwarded.
    int  monitorIdx = m_PendingDesc.monitor;
    int  monCount   = 0;
    GLFWmonitor** mons = glfwGetMonitors(&monCount);
    GLFWmonitor* mon = nullptr;
    if (monitorIdx >= 0 && monitorIdx < monCount) mon = mons[monitorIdx];
    if (!mon) mon = glfwGetPrimaryMonitor();
    if (mon) {
        if (const GLFWvidmode* mode = glfwGetVideoMode(mon)) {
            if (mode->refreshRate > 0) {
                m_RefreshRate = (double)mode->refreshRate;
            }
        }
    }
    UpdateTargetInterval();
    if (m_TargetInterval > 0.0) {
        FIRE2D_INFO((std::string("dt-snap: anchored to ") +
                     std::to_string((int)std::round(1.0 / m_TargetInterval)) +
                     "Hz (interval " +
                     std::to_string(m_TargetInterval * 1000.0) + "ms)").c_str());
    } else {
        FIRE2D_INFO("dt-snap: disabled (no refresh detected / no targetFps)");
    }

    m_InfraReady = true;
}

void Application::UpdateTargetInterval() {
    // Priority: explicit targetFps > monitor refresh. Если ни того ни другого
    // нет - snap полностью отключён, raw dt forward'ится.
    if (m_TargetFps > 0) {
        m_TargetInterval = 1.0 / (double)m_TargetFps;
    } else if (m_RefreshRate > 0.0) {
        m_TargetInterval = 1.0 / m_RefreshRate;
    } else {
        m_TargetInterval = 0.0;
    }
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
    // Сбросить глобальный scene-color grab ДО уничтожения device/окна - иначе
    // последний grab-RT (anchored через AsTexture) удалялся бы из GL на
    // static-teardown без живого контекста (UB на строгих драйверах).
    Graphics::SetSceneColorTexture(nullptr);
    Graphics::SetCurrentDevice(nullptr);
    if (m_Device) m_Device->Shutdown();

    // Парный к Platform::InitTiming() (waitable timer + timeEndPeriod на
    // Windows). Идемпотентен - безопасно даже если InitTiming не вызывался.
    Platform::ShutdownTiming();
}

void Application::LoadScene(std::unique_ptr<Scene> scene) {
    m_PendingScene = std::move(scene);
}

void Application::ApplyPendingSceneSwap() {
    if (!m_PendingScene) return;

    // Tween'ы могут держать GameObject* из старой сцены - kill all
    // (включая onKill callback'и) до уничтожения сцены.
    Animation::TweenManager::Instance().KillAll();

    // Post-эффекты могут держать материалы/текстуры старой сцены - чистим стек
    // (дефолт; persistent кросс-сценовый стек - будущее расширение). Game-code
    // переустанавливает эффекты в новой Scene::OnLoad при необходимости.
    m_PostStack.Clear();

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
    // Frame pacing. Wait до целевого present-time ДО dt-measure: game-code
    // увидит уже capped dt. Sleep большую часть, busy-wait последние ~1.5ms
    // - Windows sleep_for имеет ±1ms погрешность. При hitch'е (debug pause,
    // поток отвлёкся надолго) re-sync, не догоняя frame'а burst'ом.
    //
    // Интервал: явный targetFps cap, либо software-vsync fallback. vsync=true
    // обязан ЗНАЧИТЬ vsync: драйвер может форсить swapInterval в 0 (NVIDIA/
    // AMD панель "Vertical sync: Off") - без этого wait'а игра спамит тысячи
    // present'ов через DWM: рваный present-pacing (визуальный статтер при
    // корректной симуляции) и чёрные вспышки (композитор ловит back buffer
    // до отрисовки). Когда драйверный vsync работает - swap уже отсинхронил
    // нас к refresh'у, wait здесь ≈ 0, оверхеда нет.
    // --- Детект драйверного vsync-override ---------------------------------
    // Wall-clock интервал между входами в Frame() (независим от GetTime и
    // его staircase'ов). vsync запрошен + 32 кадра подряд быстрее половины
    // refresh-интервала → драйвер игнорирует swap interval → латчим
    // software pacing. Сброс латча при смене оконного режима (fullscreen
    // toggle меняет presentation path).
    const double wallNow = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (m_Window) {
        const bool fs = m_Window->IsFullscreen();
        if (fs != m_WasFullscreen) {
            m_WasFullscreen      = fs;
            m_VsyncOverrideLatch = false;
            m_FastFrameStreak    = 0;
            m_FrameCapInit       = false;   // ре-анкор pacing-сетки (present path сменился)
        }

        if (!m_VsyncOverrideLatch && m_Window->IsVSync() &&
            m_TargetInterval > 0.0 && m_LastFrameWall > 0.0)
        {
            const double wallDt = wallNow - m_LastFrameWall;
            if (wallDt < m_TargetInterval * 0.5) {
                if (++m_FastFrameStreak >= 32) {
                    m_VsyncOverrideLatch = true;
                    FIRE2D_WARN("vsync requested but frames outpace refresh "
                                "(driver override?) - software pacing on");
                }
            } else {
                m_FastFrameStreak = 0;
            }
        }
    }
    // Реальный wall-clock интервал кадра (steady_clock) - источник dt для
    // SOFTWARE-пейсинга: GetTime там даёт DWM vblank-staircase (окно) либо
    // QPC-экстраполяцию с re-anchor флапами (fullscreen), НЕ совпадающие с
    // сеткой пейсера → дрожащий alpha даже при ровном fps. wallNow тикает по
    // тем же steady_clock'ам, что крутят пейсер → dt = ровный cadence кадра.
    const double wallFrameDt = (m_LastFrameWall > 0.0)
        ? std::max(0.0, wallNow - m_LastFrameWall)
        : (m_TargetInterval > 0.0 ? m_TargetInterval : 1.0 / 60.0);
    m_LastFrameWall = wallNow;

    // Software-pacing политика по VsyncMode:
    //   Software  - ВСЕГДА пейсим на refresh (явный software vsync, swap не
    //               блокируется драйвером - держим кадр сами по wall-clock'у);
    //   Hardware  - software-fallback: windowed всегда (компенсация DWM
    //               blit-пути, фазируется к vblank-staircase'у GetTime),
    //               fullscreen только при латче override'а (рабочий драйверный
    //               vsync в independent flip сам держит refresh, второй wait
    //               поверх дрейфовал бы по фазе и резал fps вдвое);
    //   Off       - без pacing (free-run).
    double paceInterval = 0.0;
    if (m_TargetFps > 0) {
        paceInterval = 1.0 / (double)m_TargetFps;
    } else if (m_Window && m_TargetInterval > 0.0) {
        const VsyncMode mode = m_Window->GetVsyncMode();
        if (mode == VsyncMode::Software) {
            paceInterval = m_TargetInterval;
        } else if (mode == VsyncMode::Hardware &&
                   (!m_Window->IsFullscreen() || m_VsyncOverrideLatch)) {
            paceInterval = m_TargetInterval;
        }
    }
    m_PacingActiveDiag = (paceInterval > 0.0);

    if (paceInterval > 0.0) {
        // Pacing на НЕПРЕРЫВНОМ wall-clock'е (steady_clock), не на device
        // GetTime: vblank-staircase источник дискретен и флапает живой/
        // спящий вместе с DWM (fullscreen + оверлеи) - пейсинг на нём давал
        // vblank-skip'ы и рваный fps (полевой лог: 88-116 при 165Hz).
        // Software-vsync'у нужна только стабильная номинальная сетка -
        // wall-clock даёт её всегда; continuous-клок не может ни замёрзнуть
        // (предохранители не нужны), ни проскочить vblank (нет дискретных
        // меток - epsilon/re-anchor эквилибристика не нужна).
        const auto wallSec = [] {
            return std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        };

        const double interval = paceInterval;
        const double tNow = wallSec();
        if (!m_FrameCapInit) {
            m_NextFramePoint = tNow;
            m_FrameCapInit = true;
        }
        m_NextFramePoint += interval;
        if (tNow < m_NextFramePoint) {
            // Стратегия ожидания метки (механизм - за Platform-фасадом):
            //  - есть precise sleep (Win 1803+ high-res timer / не-Windows
            //    sleep_for): дешёвый sleep до (дедлайн - адаптивная маржа),
            //    затем busy-spin хвост - точно и почти без CPU;
            //  - нет precise sleep (старые Windows): ЧИСТЫЙ busy-spin весь
            //    зазор, sleep-стадия пропущена (sleep там дал бы ~1-2ms jitter
            //    → микроподёргивания; качество важнее CPU - спиним только
            //    idle-зазор кадра, не work).
            // Адаптивная маржа учит фактический overshoot precise-sleep'а и
            // расширяет busy-wait зону под точность системы (decay при стабильности).
            const bool pureSpin = !Platform::HasPreciseSleep();
            const double sleepUntil = m_NextFramePoint - m_SleepMargin;
            if (!pureSpin && sleepUntil > tNow) {
                Platform::PreciseSleep(sleepUntil - tNow);
                const double overshoot = wallSec() - sleepUntil;
                if (overshoot > m_SleepMargin * 0.8) {
                    m_SleepMargin = std::min(overshoot * 1.5, interval * 0.8);
                }
            }

            while (wallSec() < m_NextFramePoint) { Platform::CpuRelax(); }
        } else {
            // Опоздали к дедлайну (sleep промахнулся за m_NextFramePoint, либо
            // кадр-работа >= interval). Ординарный overshoot: точку НЕ сбрасываем
            // к tNow - держим АБСОЛЮТНУЮ сетку (m_NextFramePoint уже на +interval),
            // следующий sleep самокоротится, долгосрочная частота = ровно
            // 1/interval. Сброс к now превращал бы каждый overshoot в
            // перманентную потерю fps (144→~139) и давал бы нерегулярные скачки
            // интервала → рывки в software-режиме. Только при ГРУБОМ отставании
            // (> 1 лишнего интервала: пауза/подгрузка/debug-стоп) ре-анкорим к
            // now - чтобы не копить backlog и не догонять burst-рендером.
            if (tNow - m_NextFramePoint > interval) {
                m_NextFramePoint = tNow;
            }
        }

        // Floor маржи: с precise sleep'ом (high-res timer ~0.5ms) busy-spin'у
        // нужно меньше запаса, чем под грубый sleep (~1.5ms) - меньше холостого
        // спина. (При pure-spin маржа не используется - sleep-стадии нет.)
        const double marginFloor = Platform::HasPreciseSleep() ? 0.0006 : 0.0015;
        m_SleepMargin = std::max(marginFloor, m_SleepMargin * 0.998);
    }

    // Очистить strong-refs на ассеты, загруженные в ПРЕДЫДУЩЕМ кадре.
    // Логика: всё что было загружено через Assets::LoadX в кадре N, живо
    // как минимум до начала кадра N+1 - у game-code'а full frame чтобы
    // сохранить shared_ptr куда-то постоянно. Защищает от weak-cache trap
    // (см. AssetManager::EndFrameKeepAlive).
    m_Assets.EndFrameKeepAlive();

    // ─── DT measurement + refresh-rate-anchored snap ──────────────────────
    // OpenGL не даёт VBLANK-anchored timing (как DXGI на D3D / Metal /
    // VK_GOOGLE_display_timing), поэтому raw CPU-clock dt jитерится ±1-2ms.
    // Делаем то что Unity на D3D получает бесплатно: snap к ближайшему
    // N*(1/refreshRate) если в tolerance. Drift копится в rawDt =
    // realElapsed - totalReturned, поэтому сумма всех dt сходится к
    // wall-clock - таймеры/cooldown'ы не плывут (5s timer срабатывает ровно
    // через 5s wall-clock). Frame drop (33ms кадр) snap'ается к 2*interval
    // - корректно как двойной шаг, не сбрасывает carry.
    const double tNow       = m_Device->GetTime();
    const double realElapsed = tNow - m_AppStartTime;
    // rawDt может выйти ОТРИЦАТЕЛЬНЫМ: VBLANK-anchored GetTime - ступенчатая
    // функция (обновляется раз в refresh), и при vsync-off (кадры чаще
    // refresh'а) snap ниже дотягивает dt до полного интервала - totalReturned
    // обгоняет ступеньку, промежуточные кадры видят rawDt < 0. Отрицательный
    // dt в game-коде ломает таймеры (max(0, t - dt) НАДУВАЕТ их из нуля:
    // на практике это давало самопроизвольный прыжок каждый второй refresh).
    // Клампим до 0 - carry самовыправится на следующей ступеньке.
    const double rawDt = std::max(0.0, realElapsed - m_TotalDtReturned);
    float dt = (float)rawDt;
    if (m_TargetInterval > 0.0) {
        // Trust-path (dt = N*refresh, безусловный снап) корректен ТОЛЬКО когда
        // present реально залочен на vblank ДРАЙВЕРОМ: кадры физически выводятся
        // на refresh-границах, поэтому равномерный alpha совпадает с равномерным
        // выводом. Это Hardware-режим с РАБОЧИМ (не override'нутым) драйверным
        // vsync'ом - и fullscreen (independent flip), и окно (DWM composit +
        // DwmFlush). Там GetTime в fullscreen - сырой QPC (DWM усыпил композитор,
        // vblank-staircase замёрз) со scheduler-шумом ±1-3ms и source-флапами
        // (zero-dt/выбросы); шум через snap-tolerance/carry ломал шаг
        // accumulator'а → дёрганый RenderAlpha. Раз present залочен на refresh -
        // "доверяем vsync": dt = N*refresh, N>=1 (кадр презентнут → refresh
        // прошёл, гасит zero-dt флапы), снап безусловный - шум не течёт в
        // accumulator. Реальный multi-refresh hitch = честный N*interval.
        //
        // Любой ДРУГОЙ случай (present НЕ залочен драйвером на vblank): либо
        // SOFTWARE-пейсер (Software-режим / Hardware с залатченным override'ом),
        // либо vsync Off (free-run, swapInterval 0, без пейсинга). Кадр
        // выводится НЕ на refresh-границе, а в свой реальный wall-clock момент
        // (в Off - немедленно, отсюда tearing). dt берём из wallFrameDt
        // (steady_clock = реальный интервал кадра), а НЕ из GetTime: GetTime -
        // это DWM vblank-staircase (окно: обновляется раз в refresh - при
        // 1000+ fps большинство кадров видят rawDt≈0, потом burst на тике →
        // дёрганый alpha) либо QPC-extrap с re-anchor флапами (fullscreen).
        // wallFrameDt трекает фактический cadence → движение гладкое (в Off
        // остаётся ЛИШЬ tearing от немедленного present, не дрожь позиции).
        const bool vblankLocked =
            m_Window && m_TargetFps == 0 &&
            m_Window->GetVsyncMode() == VsyncMode::Hardware &&
            !m_VsyncOverrideLatch;

        if (vblankLocked) {
            double n = std::round(rawDt / m_TargetInterval);
            if (n < 1.0) {
                n = 1.0;
            }
            dt = (float)(n * m_TargetInterval);
        } else {
            dt = (float)wallFrameDt;
        }
    }
    m_TotalDtReturned += (double)dt;
    // Экспортируем dt как Time::DeltaTime() - Unity-equivalent для game-code'а.
    Time::SetDeltaTime(dt);
    // Передаём dt в GraphicsContext, чтобы Shader::Bind мог заполнить
    // u_DeltaTime в EngineConstants UBO.
    Graphics::SetFrameDeltaTime(dt);

    // Hot-reload шейдеров - дросселено внутри (полл раз в 0.5s), no-op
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

    // Tween advance - раньше Scene::Update, чтобы tweened-значения
    // (position/color/etc) были актуальны на момент пользовательских OnUpdate.
    Animation::TweenManager::Instance().Tick(dt);

    // Фиксированный шаг - вызывает OnFixedUpdate у объектов 0..N раз за кадр.
    // Source of truth - Time::FixedDeltaTime() (Unity-style).
    const float fixedStep = Time::FixedDeltaTime();

    // dt-snap: если измеренный dt близок к целому числу fixedStep'ов, кормим
    // accumulator РОВНО этим числом. Стабилизирует leftover ≈ 0 при
    // physics_rate == render_rate, убирая alpha-дрейф от того, что реальный
    // monitor refresh не идеально совпадает с fixedStep (59.94 vs 60.000,
    // ±vsync slip). Game logic (Scene::Update, tweens) видит исходный dt -
    // snap'аем только то, что идёт в physics integrator.
    // Tol 2ms: > typical vsync jitter (±0.5ms), < явный hitch (5ms+) который
    // маскировать нельзя.
    // Tolerance 0.5ms (не 2ms!): vblank-кратные dt чужого refresh'а попадали
    // в 2ms-окно fixed-сетки - 3 vblank'а 165Hz = 18.18ms снапались к 20ms,
    // аккумулятор получал фантомные +1.8ms на такой кадр и физика бежала
    // быстрее (полевой лог: fixedHz 51.5-51.9 вместо 50.0). На 144Hz
    // обратное: 20.83ms резалось до 20. Честный match render==fixed rate
    // (50fps дисплей) сидит в ±0.5ms.
    float accumDt = dt;
    const float n = std::round(accumDt / fixedStep);
    if (n > 0.0f && std::abs(accumDt - n * fixedStep) < 0.0005f) {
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

    // Render-time interpolation alpha - доля следующего fixed step'а,
    // накопившаяся к моменту рендера. SpriteBatch и camera follow используют
    // для lerp(prev, cur, alpha) → плавное движение независимо от variance
    // compute-dt vs uniform vsync display rate (классическая Glenn Fiedler
    // "Fix Your Timestep!" interpolation).
    Graphics::SetRenderAlpha(m_FixedAccum / fixedStep);

    // Переменный шаг - вызывает OnUpdate у объектов один раз.
    m_Scene->Update(dt);

    RenderOnly();

    // Смена сцены - в конце кадра, после рендера.
    ApplyPendingSceneSwap();
}

void Application::RenderOnly() {
    if (m_Rendering) return;
    m_Rendering = true;

    if (auto* cam = Graphics::MainCamera()) {
        cam->SetViewport(m_Window->Width(), m_Window->Height());
    }

    const uint32_t W = m_Window->Width();
    const uint32_t H = m_Window->Height();
    const RHI::Viewport vp{ 0, 0, (int)W, (int)H };

    // RT-путь активен если включён linear-пайплайн ЛИБО есть активные post-
    // эффекты (пост форсит scene→RT независимо от linear-toggle). Формат RT:
    // linear → RGBA8_SRGB (перцептуальный store, как раньше), non-linear+post
    // → RGBA8 (сырой store, без sRGB-кодирования). Если RT не создался -
    // fallback на legacy прямой рендер в backbuffer.
    const bool linear   = Graphics::ColorPipeline::LinearEnabled();
    const bool needPost = m_PostStack.HasActiveEffects();
    const RHI::PixelFormat sceneFmt = linear ? RHI::PixelFormat::RGBA8_SRGB
                                             : RHI::PixelFormat::RGBA8;
    // Refraction: материал с grabsSceneColor требует scene-color grab (Unity
    // _CameraOpaqueTexture) - форсит RT-путь даже без linear/post.
    const bool needGrab = m_Scene->NeedsSceneColorGrab();
    // hasStencil только когда есть post (occluder mask). Legacy/linear-only путь
    // остаётся без stencil - байт-идентичен прежнему поведению.
    const bool useRT = (linear || needPost || needGrab)
                     && EnsureSceneRT(W, H, sceneFmt, /*hasStencil=*/needPost);

    // Scene-color grab callback ставится на сцену ТОЛЬКО на RT-пути (в backbuffer
    // грабить нечего). Clear-at-frame-start: no-grab кадр не должен сэмплить
    // stale-grab прошлого кадра. Callback фаерится в Scene::Render между Pass1/Pass2.
    Graphics::SetSceneColorTexture(nullptr);
    if (useRT && needGrab) {
        m_Scene->m_OnAfterOpaque = [this, W, H] {
            Graphics::SetSceneColorTexture(
                m_SceneColorGrab.Grab(m_SceneRT->Handle(), W, H, m_SceneRTFmt));
        };
    } else {
        m_Scene->m_OnAfterOpaque = {};
    }

    if (!useRT) {
        // ── LEGACY-путь (linear OFF, нет post): байт-в-байт как раньше ──────
        m_Device->SetViewport(vp);
        m_Device->SetClearColor(m_Scene->clearColor);
        m_Device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        // Сцена: единый sorted-проход по m_RendererMgr.Active() (см. Scene::Render).
        m_Scene->Render();
        // Инфраструктурный оверлей (ImGui, debug) - Application-уровень.
        OnRender();
        m_Window->SwapBuffers();
        m_Rendering = false;
        return;
    }

    // ── RT-путь (linear ИЛИ активный post) ──────────────────────────────────
    m_Device->BindRenderTarget(m_SceneRT->Handle());  // auto-viewport = RT size
    // clearColor линеаризуется ТОЛЬКО под linear (operand в linear-пространстве
    // sRGB8-RT; glClear кодирует linear→sRGB на store). Под non-linear RT -
    // сырой clearColor (gamma-space store), как в legacy.
    m_Device->SetClearColor(linear
        ? Graphics::ColorPipeline::ToRender(m_Scene->clearColor)
        : m_Scene->clearColor);
    uint32_t clearFlags = RHI::ClearFlag_Color | RHI::ClearFlag_Depth;
    if (needPost) {
        // sceneRT имеет stencil (occluder mask) - сбрасываем occluder-биты в 0
        // каждый кадр. StencilDisabled восстанавливает полную write-маску
        // (ApplyStencilState contract); иначе writeMask=0, оставшийся от резолва
        // прошлого кадра, замаскировал бы glClear(stencil) в no-op.
        m_Device->SetStencilState(Graphics::StencilDisabled());
        clearFlags |= RHI::ClearFlag_Stencil;
    }
    m_Device->Clear(clearFlags);

    m_Scene->Render();
    OnRender();        // оверлей рисуется ВНУТРИ sceneRT (консистентно)
    m_SceneRT->Resolve();

    // sceneRT сэмпл даёт linear под linear-пайплайном (RGBA8_SRGB авто-декод),
    // иначе gamma-space (RGBA8). Пост-цепочка сохраняет это цвет-пространство.
    Graphics::PostProcessResult finalFrame;
    if (needPost) {
        // INVARIANT: MainCamera остаётся камерой сцены (Execute гардит null) -
        // EngineConstants (u_InvViewProj) во время post отражают мир сцены.
        // Рабочий формат интермедиатов:
        //  - linear + float-RT есть: RGBA16F - истинная linear-цепочка без
        //    per-stage 8-бит requantization (нет banding в градиентах);
        //  - linear, float-RT нет (GLES3/WebGL2 без EXT_color_buffer_float):
        //    RGBA8_SRGB - тоже linear-цепочка (sRGB сэмпл авто-декодит / store
        //    кодит), но 8-бит perceptual точность per stage. Не молчим о no-post;
        //  - non-linear: RGBA8 (gamma-space, как сцена).
        const RHI::PixelFormat workFmt =
            linear ? (m_Device->SupportsColorRenderableFloat()
                          ? RHI::PixelFormat::RGBA16F
                          : RHI::PixelFormat::RGBA8_SRGB)
                   : RHI::PixelFormat::RGBA8;
        // Occluder mask: резолвим stencil-метки scene-прохода в R8 (FBO делит
        // stencil RB scene-RT). Безусловно когда post активен (один дешёвый R8-
        // квад) - помеченный кастом-меш учитывается без Scene round-trip'а; ноль
        // окклюдеров → маска вся 0 → эффект везде (дефолт). nullptr при сбое RT
        // → Execute трактует как "маски нет".
        auto maskTex = m_PostFxMask.ProduceMask(m_SceneRT->Handle(), W, H);
        finalFrame = m_PostStack.Execute(m_SceneRT->AsTexture(), W, H, workFmt,
                                         /*sceneIsLinear=*/linear, maskTex);
    } else {
        finalFrame = { m_SceneRT->AsTexture(), /*isLinear=*/linear };
    }

    m_Device->BindRenderTarget(nullptr);
    m_Device->SetViewport(vp);
    PresentFrame(finalFrame);
    m_Window->SwapBuffers();

    m_Rendering = false;
}

bool Application::EnsureSceneRT(uint32_t w, uint32_t h, RHI::PixelFormat colorFmt,
                               bool hasStencil) {
    if (w == 0 || h == 0) return false;
    if (m_SceneRT && m_SceneRT->Width() == w && m_SceneRT->Height() == h
        && m_SceneRTFmt == colorFmt && m_SceneRTHasStencil == hasStencil) {
        return true;
    }
    // Пересоздаём scene-RT - mask держит ЗАИМСТВОВАННЫЙ stencil RB старого RT,
    // инвалидируем до его уничтожения (иначе dangling RB-handle). Grab - pooled
    // RT размера scene-RT, тоже сбрасываем на resize/смене формата.
    m_PostFxMask.Invalidate();
    m_SceneColorGrab.Invalidate();

    Graphics::RenderTextureOptions o;
    o.colorFormat = colorFmt;                      // linear → RGBA8_SRGB; non-linear+post → RGBA8
    o.hasDepth    = true;                          // паритет с backbuffer (depth clear)
    o.hasStencil  = hasStencil;                    // occluder mask пишет stencil-бит в scene-проходе
    o.sampleCount = 1;                             // non-MSAA: избегаем флаки sRGB-MSAA (TODO MSAA)
    o.filter      = RHI::TextureFilter::Linear;    // present 1:1 (Linear==Nearest на integer-
                                                   // aligned), но stage-0 post (рефракция/blur)
                                                   // сэмплит со смещением - Linear интерполирует
    o.debugName   = "EngineSceneRT";
    m_SceneRT = Graphics::RenderTexture::Create(w, h, o);
    if (m_SceneRT) {
        m_SceneRTFmt        = colorFmt;
        m_SceneRTHasStencil = hasStencil;
    } else {
        FIRE2D_WARN("Application: sceneRT creation failed - fallback на прямой backbuffer");
    }
    return m_SceneRT != nullptr;
}

void Application::PresentFrame(const Graphics::PostProcessResult& result) {
    // Lazy-init present-ресурсов. Шейдер - движковый built-in LinearPresent
    // (HLSL → Fire2DShaderc → мульти-таргет .fgs). НИКАКОГО backend-специфичного
    // GLSL в Application - RHI-абстракция не протекает, present-pass портируется
    // на Vulkan/D3D/Metal автоматически. VS - passthrough (a_Pos уже clip-space,
    // без камеры/u_ViewProj), FS - OETF.
    if (!m_PresentMat) {
        auto shader = Graphics::BuiltinShaders::LinearPresent();
        if (!shader) {
            FIRE2D_ERROR("Application: built-in LinearPresent shader unavailable");
            return;
        }
        m_PresentMat  = std::make_shared<Graphics::Material>(shader);
        m_PresentMesh = Graphics::Primitives::Quad(
            Rect{ -1.0f, -1.0f, 2.0f, 2.0f }, Fire2D::Color::White());
        m_PresentMesh->SetMaterial(m_PresentMat);
    }
    if (!m_PresentMat || !m_PresentMesh || !result.texture) return;

    m_PresentMat->SetTexture("_MainTex", result.texture, 0);
    // OETF (linear→sRGB) нужен ТОЛЬКО если сэмпл финальной текстуры linear
    // (result.isLinear) И backbuffer НЕ кодирует аппаратно (GLES3/WebGL2).
    // Non-linear post-цепочка отдаёт уже gamma-space значения → копия 1:1.
    const bool applyOetf = result.isLinear && !m_Device->BackbufferIsSrgbEncoded();
    m_PresentMat->SetFloat("_ApplyOETF", applyOetf ? 1.0f : 0.0f);
    m_PresentMesh->Draw();
}

void Application::EmscriptenFrameThunk(void* self) {
    static_cast<Application*>(self)->Frame();
}

void  Application::SetFixedStep(float dt) { Time::SetFixedDeltaTime(dt); }
float Application::FixedStep() const      { return Time::FixedDeltaTime(); }

// Пути файловой системы - тонкие обёртки над Fire2D::Platform (identity уже
// проставлена в InitInfrastructure из WindowDesc).
const std::string& Application::PersistentDataPath() const { return Platform::PersistentDataPath(); }
const std::string& Application::DataPath() const           { return Platform::DataPath(); }
const std::string& Application::TemporaryCachePath() const { return Platform::TemporaryCachePath(); }

void Application::SetTargetFps(int fps) {
    m_TargetFps    = fps > 0 ? fps : 0;
    m_FrameCapInit = false; // reset accumulator, следующий Frame() re-init
    UpdateTargetInterval(); // dt-snap re-anchor (priority: targetFps > refresh)
}

void Application::Run() {
    // 1. Пользовательский pre-init hook видит дефолтный WindowDesc и может
    //    его переписать (settings.ini / fullscreen toggle / etc).
    OnPreInit(m_PendingDesc);

    // 2. Создаём Window + RHI + Audio с финальным desc.
    InitInfrastructure();

    // 3. Сценовый init.
    OnInit();

    // Если OnInit вызвал LoadScene - применить сразу, до первого кадра.
    ApplyPendingSceneSwap();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(&Application::EmscriptenFrameThunk, this, 0, 1);
#else
    while (m_Running) Frame();
#endif
}

} // namespace Fire2D
