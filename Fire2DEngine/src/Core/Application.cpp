#include "Fire2D/Core/Application.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Vertex2D.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/RHI/RenderState.h"
#include "Fire2D/Physics/PhysicsWorld.h"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <string>
#include <thread>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

#ifdef _WIN32
    #include <windows.h>
    #include <timeapi.h>
    // Флаг high-res waitable timer добавлен в Win10 1803 SDK. Определяем сами,
    // если сборка идёт против более старых заголовков (значение из docs).
    // Рантайм на Windows < 1803 / Win8 всё равно вернёт NULL на этот флаг →
    // CreateWaitableTimerExW даст nullptr → пейсер падает на sleep_for-путь.
    #ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
        #define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
    #endif
#endif

namespace {
// Подсказка CPU внутри busy-spin'а: уступает execution-ресурсы SMT-сиблингу
// и снижает энергопотребление спина (x86 PAUSE). No-op на прочих арх (WASM/ARM).
inline void CpuRelax() {
#if defined(_WIN32)
    YieldProcessor();
#elif defined(__i386__) || defined(__x86_64__)
    __builtin_ia32_pause();
#endif
}
} // namespace

namespace Fire2D {

Application::Application(const WindowDesc& desc)
    : m_PendingDesc(desc) {
    // Никакая infrastructure не создаётся в constructor'е. Дано пользователю
    // override'ить OnPreInit(WindowDesc&) и поменять settings — Window/RHI
    // создаются позже в Run() → InitInfrastructure().
}

void Application::InitInfrastructure() {
    if (m_InfraReady) return;

#ifdef _WIN32
    // timeBeginPeriod(1) - стандарт для игр: без него sleep_for будит поток
    // с гранулярностью таймера ОС (15.6ms default; Win11 - per-process,
    // чужие процессы разрешение НЕ поднимают). Frame pacing спит ~4.5ms на
    // кадр - просыпание через 15-31ms давало стопы и fps ~120 при цели 165
    // (полевой лог: max dt 30-36ms при swapMax 3-6ms). Парный timeEndPeriod
    // - в деструкторе.
    timeBeginPeriod(1);

    // Высокоточный waitable-timer (Win10 1803+): гранулярность ~0.5ms против
    // ~1-1.5ms у sleep_for. На 144Hz+ (interval 6.94ms) промах sleep'а за
    // дедлайн заставлял пейсер догонять burst'ом (fps скакал 140↔146, дрожь
    // тайлов). С таким таймером промах <0.5ms - busy-spin его дочищает, present
    // ложится на сетку. NULL при Windows < 1803 → fallback на sleep_for.
    m_HiResTimer = CreateWaitableTimerExW(
        nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (m_HiResTimer) {
        FIRE2D_INFO("Frame pacing: high-resolution waitable timer active (~0.5ms)");
    } else {
        FIRE2D_INFO("Frame pacing: high-res timer unavailable (Windows < 1803) "
                    "- fallback на чистый busy-spin (качество > CPU)");
    }
#endif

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
    // нет — snap полностью отключён, raw dt forward'ится.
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
    Graphics::SetCurrentDevice(nullptr);
    if (m_Device) m_Device->Shutdown();

#ifdef _WIN32
    if (m_HiResTimer) {
        CloseHandle((HANDLE)m_HiResTimer);
        m_HiResTimer = nullptr;
    }
    if (m_InfraReady) {
        timeEndPeriod(1);   // парный к timeBeginPeriod в InitInfrastructure
    }
#endif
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
    // Frame pacing. Wait до целевого present-time ДО dt-measure: game-code
    // увидит уже capped dt. Sleep большую часть, busy-wait последние ~1.5ms
    // — Windows sleep_for имеет ±1ms погрешность. При hitch'е (debug pause,
    // поток отвлёкся надолго) re-sync, не догоняя frame'а burst'ом.
    //
    // Интервал: явный targetFps cap, либо software-vsync fallback. vsync=true
    // обязан ЗНАЧИТЬ vsync: драйвер может форсить swapInterval в 0 (NVIDIA/
    // AMD панель "Vertical sync: Off") — без этого wait'а игра спамит тысячи
    // present'ов через DWM: рваный present-pacing (визуальный статтер при
    // корректной симуляции) и чёрные вспышки (композитор ловит back buffer
    // до отрисовки). Когда драйверный vsync работает — swap уже отсинхронил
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
            // Стратегия ожидания метки:
            //  - high-res timer (Win 1803+) / не-Windows: дешёвый sleep до
            //    (дедлайн - адаптивная маржа), затем busy-spin хвост - точно
            //    и почти без CPU;
            //  - старые Windows БЕЗ high-res timer'а: ЧИСТЫЙ busy-spin весь
            //    зазор, sleep-стадия пропущена. sleep_for там даёт ~1-2ms
            //    jitter → микроподёргивания; качество важнее CPU (спиним только
            //    idle-зазор кадра, не work). См. лог в InitInfrastructure.
            // Адаптивная маржа учит фактический overshoot sleep'а и расширяет
            // busy-wait зону под точность системы (медленный decay при стабильности).
            bool pureSpin = false;
#ifdef _WIN32
            pureSpin = (m_HiResTimer == nullptr);
#endif
            const double sleepUntil = m_NextFramePoint - m_SleepMargin;
            if (!pureSpin && sleepUntil > tNow) {
                const double waitSec = sleepUntil - tNow;
#ifdef _WIN32
                // pureSpin == false на Windows ⇒ m_HiResTimer валиден.
                // Relative due-time в 100ns-тиках (отрицательное = относит.),
                // точность ~0.5ms против ~1-1.5ms у sleep_for.
                LARGE_INTEGER due;
                due.QuadPart = -(LONGLONG)(waitSec * 1.0e7);
                if (due.QuadPart < 0 &&
                    SetWaitableTimerEx((HANDLE)m_HiResTimer, &due,
                                       0, nullptr, nullptr, nullptr, 0)) {
                    WaitForSingleObject((HANDLE)m_HiResTimer, INFINITE);
                }
#else
                std::this_thread::sleep_for(std::chrono::microseconds(
                    (int64_t)(waitSec * 1'000'000.0)));
#endif
                const double overshoot = wallSec() - sleepUntil;
                if (overshoot > m_SleepMargin * 0.8) {
                    m_SleepMargin = std::min(overshoot * 1.5, interval * 0.8);
                }
            }

            while (wallSec() < m_NextFramePoint) { CpuRelax(); }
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

        // Floor маржи: с high-res timer'ом (~0.5ms) busy-spin'у нужно меньше
        // запаса, чем под грубый sleep_for (~1.5ms) - меньше холостого спина.
        const double marginFloor = m_HiResTimer ? 0.0006 : 0.0015;
        m_SleepMargin = std::max(marginFloor, m_SleepMargin * 0.998);
    }

    // Очистить strong-refs на ассеты, загруженные в ПРЕДЫДУЩЕМ кадре.
    // Логика: всё что было загружено через Assets::LoadX в кадре N, живо
    // как минимум до начала кадра N+1 — у game-code'а full frame чтобы
    // сохранить shared_ptr куда-то постоянно. Защищает от weak-cache trap
    // (см. AssetManager::EndFrameKeepAlive).
    m_Assets.EndFrameKeepAlive();

    // ─── DT measurement + refresh-rate-anchored snap ──────────────────────
    // OpenGL не даёт VBLANK-anchored timing (как DXGI на D3D / Metal /
    // VK_GOOGLE_display_timing), поэтому raw CPU-clock dt jитерится ±1-2ms.
    // Делаем то что Unity на D3D получает бесплатно: snap к ближайшему
    // N*(1/refreshRate) если в tolerance. Drift копится в rawDt =
    // realElapsed - totalReturned, поэтому сумма всех dt сходится к
    // wall-clock — таймеры/cooldown'ы не плывут (5s timer срабатывает ровно
    // через 5s wall-clock). Frame drop (33ms кадр) snap'ается к 2*interval
    // — корректно как двойной шаг, не сбрасывает carry.
    const double tNow       = m_Device->GetTime();
    const double realElapsed = tNow - m_AppStartTime;
    // rawDt может выйти ОТРИЦАТЕЛЬНЫМ: VBLANK-anchored GetTime - ступенчатая
    // функция (обновляется раз в refresh), и при vsync-off (кадры чаще
    // refresh'а) snap ниже дотягивает dt до полного интервала - totalReturned
    // обгоняет ступеньку, промежуточные кадры видят rawDt < 0. Отрицательный
    // dt в game-коде ломает таймеры (max(0, t - dt) НАДУВАЕТ их из нуля:
    // в Buddy это давало самопроизвольный прыжок каждый второй refresh).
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
        // А вот когда кадр держит SOFTWARE-ПЕЙСЕР (Software-режим, либо Hardware
        // с залатченным override'ом - драйвер форсит vsync off) - present НЕ
        // синхронизирован с vblank (swapInterval 0): кадры выводятся в моменты
        // пейсера. Здесь dt берём НЕ из GetTime, а из wallFrameDt (steady_clock,
        // та же шкала, что крутит пейсер): GetTime даёт DWM vblank-staircase
        // (окно) / QPC-extrap с re-anchor флапами (fullscreen) - не по сетке
        // пейсера → дрожащий alpha даже при ровном fps. wallFrameDt = реальный
        // интервал кадра по часам пейсера → alpha ровно трекает cadence.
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
        } else if (m_PacingActiveDiag) {
            dt = (float)wallFrameDt;
        }
        // иначе (vsync-off free-run, без пейсинга) dt = rawDt (реальный,
        // уже clamp'нут >= 0).
    }
    m_TotalDtReturned += (double)dt;
    // Экспортируем dt как Time::DeltaTime() — Unity-equivalent для game-code'а.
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

    const uint32_t W = m_Window->Width();
    const uint32_t H = m_Window->Height();
    const RHI::Viewport vp{ 0, 0, (int)W, (int)H };

    // Linear-пайплайн: рисуем сцену в sRGB8 RT, затем present-pass с OETF.
    // Если toggle OFF или RT не создался — fallback на прямой рендер в
    // backbuffer (старый путь, байт-в-байт). Все три ноги (sRGB-текстуры,
    // линеаризация цветов, present-encode) активны только вместе.
    const bool linear = Graphics::ColorPipeline::LinearEnabled()
                        && EnsureSceneRT(W, H);

    if (linear) {
        m_Device->BindRenderTarget(m_SceneRT->Handle());  // auto-viewport = RT size
        // clearColor линеаризуется (operand в linear-пространстве RT). Фаза 4
        // визуально подтвердила: glClear на sRGB-attachment'е КОДИРУЕТ
        // linear->sRGB на store (фон под linear ON идентичен OFF), поэтому
        // передавать linear(clearColor) - верно (а не сырой sRGB).
        m_Device->SetClearColor(Graphics::ColorPipeline::ToRender(m_Scene->clearColor));
        m_Device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

        m_Scene->Render();
        OnRender();        // оверлей рисуется ВНУТРИ sceneRT (консистентно)

        m_SceneRT->Resolve();
        m_Device->BindRenderTarget(nullptr);
        m_Device->SetViewport(vp);
        PresentLinearFrame();
    } else {
        m_Device->SetViewport(vp);
        m_Device->SetClearColor(m_Scene->clearColor);
        m_Device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

        // Сцена: SpriteBatch для SpriteRenderer'ов + OnRender для каждого объекта.
        m_Scene->Render();
        // Инфраструктурный оверлей (ImGui, debug) — Application-уровень.
        OnRender();
    }

    m_Window->SwapBuffers();

    m_Rendering = false;
}

bool Application::EnsureSceneRT(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0) return false;
    if (m_SceneRT && m_SceneRT->Width() == w && m_SceneRT->Height() == h) {
        return true;
    }
    Graphics::RenderTextureOptions o;
    o.colorFormat = RHI::PixelFormat::RGBA8_SRGB; // linear blend + perceptual 8-бит store
    o.hasDepth    = true;                          // паритет с backbuffer (depth clear)
    o.sampleCount = 1;                             // non-MSAA: избегаем флаки sRGB-MSAA (TODO MSAA)
    o.filter      = RHI::TextureFilter::Nearest;   // present 1:1, без фильтрации
    o.debugName   = "EngineSceneRT";
    m_SceneRT = Graphics::RenderTexture::Create(w, h, o);
    if (!m_SceneRT) {
        FIRE2D_WARN("Application: linear sceneRT creation failed - fallback на прямой backbuffer");
    }
    return m_SceneRT != nullptr;
}

void Application::PresentLinearFrame() {
    // Lazy-init present-ресурсов: passthrough-VS (a_Pos = clip-space, без
    // камеры/u_ViewProj) + OETF-FS. Blend OFF (непрозрачная 1:1 копия).
    if (!m_PresentMat) {
        static const char* kVS =
            "#version 300 es\n"
            "precision highp float;\n"
            "layout(location=0) in vec2 a_Pos;\n"
            "layout(location=1) in vec2 a_UV;\n"
            "layout(location=2) in vec4 a_Color;\n"
            "out vec2 v_UV;\n"
            "void main(){ v_UV = a_UV; gl_Position = vec4(a_Pos, 0.0, 1.0); }\n";
        static const char* kFS =
            "#version 300 es\n"
            "precision mediump float;\n"
            "in vec2 v_UV;\n"
            "uniform sampler2D _MainTex;\n"
            "uniform int u_ApplyOETF;\n"     // 1 = encode linear->sRGB в шейдере
            "out vec4 o_Color;\n"
            "vec3 linToSrgb(vec3 c){\n"
            "  vec3 lo = c * 12.92;\n"
            "  vec3 hi = 1.055 * pow(c, vec3(1.0/2.4)) - 0.055;\n"
            "  return mix(lo, hi, step(vec3(0.0031308), c));\n"
            "}\n"
            "void main(){\n"
            "  vec4 c = texture(_MainTex, v_UV);\n"
            "  if (u_ApplyOETF != 0) c.rgb = linToSrgb(c.rgb);\n"
            "  o_Color = c;\n"
            "}\n";
        RHI::RenderState st;
        st.blend.enabled = false;
        auto shader = Graphics::Shader::FromSource(
            kVS, kFS, Graphics::StandardVertex2DLayout(), st, "LinearPresent");
        if (!shader) {
            FIRE2D_ERROR("Application: linear present shader compile failed");
            return;
        }
        m_PresentMat  = std::make_shared<Graphics::Material>(shader);
        m_PresentMesh = Graphics::Primitives::Quad(
            Rect{ -1.0f, -1.0f, 2.0f, 2.0f }, Fire2D::Color::White());
        m_PresentMesh->SetMaterial(m_PresentMat);
    }
    if (!m_PresentMat || !m_PresentMesh || !m_SceneRT) return;

    m_PresentMat->SetTexture("_MainTex", m_SceneRT->AsTexture(), 0);
    // OETF в шейдере нужен только если backbuffer НЕ кодирует аппаратно
    // (GLES3/WebGL2 = true → нужен; будущий _SRGB swapchain = false → skip).
    m_PresentMat->SetInt("u_ApplyOETF", m_Device->BackbufferIsSrgbEncoded() ? 0 : 1);
    m_PresentMesh->Draw();
}

void Application::EmscriptenFrameThunk(void* self) {
    static_cast<Application*>(self)->Frame();
}

void  Application::SetFixedStep(float dt) { Time::SetFixedDeltaTime(dt); }
float Application::FixedStep() const      { return Time::FixedDeltaTime(); }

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

    // Если OnInit вызвал LoadScene — применить сразу, до первого кадра.
    ApplyPendingSceneSwap();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(&Application::EmscriptenFrameThunk, this, 0, 1);
#else
    while (m_Running) Frame();
#endif
}

} // namespace Fire2D
