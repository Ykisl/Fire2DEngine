#include "Fire2D/Core/Application.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Core/Time.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/ShadowMap.h"
#include "Fire2D/Graphics/PostProcess/ColorGrading.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/IO/Image/PngDecode.h"   // IO::FlipPixelsY (CaptureBackbuffer)
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Platform/PlatformPaths.h"
#include "Fire2D/Core/ProjectSettings.h"
#ifdef __ANDROID__
    #include "Fire2D/Platform/AndroidPlugins.h"
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

namespace Fire2D {

Application::Application(const WindowDesc& desc)
    : m_PendingDesc(desc) {
    // Никакая infrastructure не создаётся в constructor'е. Дано пользователю
    // override'ить OnPreInit(WindowDesc&) и поменять settings - GraphicsOutput/RHI
    // создаются позже в Run() → InitInfrastructure().
}

namespace {

#ifndef FIRE2D_RHI_ORDER
#define FIRE2D_RHI_ORDER "gles3"
#endif

std::vector<RHI::GraphicsAPI> ParseBackendList(std::string list) {
    std::vector<RHI::GraphicsAPI> order;
    for (char& c : list) c = char(std::tolower((unsigned char)c));
    std::size_t pos = 0;
    while (pos <= list.size()) {
        const std::size_t end = std::min(list.find(',', pos), list.size());
        const std::string name = list.substr(pos, end - pos);
        if (name == "d3d12")                   order.push_back(RHI::GraphicsAPI::Direct3D12);
        if (name == "gles3" || name == "gles") order.push_back(RHI::GraphicsAPI::OpenGLES3);
        pos = end + 1;
    }
    return order;
}

// Порядок бэкендов: FIRE2D_RHI=d3d12 | gles3 | "d3d12,gles3" - явный список
// (диагностика, тесты); иначе - порядок сборки (FIRE2D_RHI_BACKENDS).
std::vector<RHI::GraphicsAPI> BackendOrder() {
    if (const char* env = std::getenv("FIRE2D_RHI"); env && *env) {
        std::vector<RHI::GraphicsAPI> order = ParseBackendList(env);
        if (!order.empty()) {
            FIRE2D_INFO("FIRE2D_RHI override: " + std::string(env));
            return order;
        }
    }
    return ParseBackendList(FIRE2D_RHI_ORDER);
}

const char* BackendName(RHI::GraphicsAPI api) {
    return api == RHI::GraphicsAPI::Direct3D12 ? "Direct3D 12" : "OpenGL ES 3";
}

} // namespace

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
    // src/Platform/PlatformTime_*.cpp; Application пейсер зовёт Platform::*.
    Platform::InitTiming();

    // Бэкенды по порядку: окно под бэкенд (GL-контекст или голая поверхность для
    // D3D12) + устройство. Не вышло - окно закрывается, пробуем следующий.
    for (const RHI::GraphicsAPI api : BackendOrder()) {
        const WindowSurface surface = api == RHI::GraphicsAPI::OpenGLES3
                                    ? WindowSurface::OpenGLES : WindowSurface::None;
        m_GraphicsOutput = std::make_unique<Window>(m_PendingDesc, surface);
        if (m_GraphicsOutput->IsValid()) {
            m_Device = RHI::CreateDevice(api);
            RHI::DeviceInitInfo info;
            info.glProcLoader = m_GraphicsOutput->GLProcLoader();
            info.nativeWindow = m_GraphicsOutput->NativeWindowHandle();
            info.width        = m_GraphicsOutput->Width();
            info.height       = m_GraphicsOutput->Height();
            const char* dbg   = std::getenv("FIRE2D_D3D12_DEBUG");
            info.debugLayer   = dbg && *dbg && *dbg != '0';
            if (m_Device && m_Device->Initialize(info)) {
                FIRE2D_INFO(std::string("Render backend: ") + BackendName(api));
                std::string features;
                for (uint8_t f = 0; f < uint8_t(RHI::DeviceFeature::Count); ++f)
                    if (m_Device->IsFeatureSupported(RHI::DeviceFeature(f)))
                        features += std::string(features.empty() ? "" : ", ") + RHI::DeviceFeatureName(RHI::DeviceFeature(f));
                FIRE2D_INFO("Render features: " + (features.empty() ? std::string("none") : features));
                // Сжатые форматы текстур, которые GPU читает как есть (остальные -
                // распаковка на CPU; запрос из игры - Graphics::GetTextureFormatSupport).
                std::string blocks;
                for (auto [fmt, name] : { std::pair{ RHI::PixelFormat::BC7, "BC7" }, std::pair{ RHI::PixelFormat::BC6H, "BC6H" } })
                    if (m_Device->SupportsTextureFormat(fmt)) blocks += std::string(blocks.empty() ? "" : ", ") + name;
                FIRE2D_INFO("Compressed textures: " + (blocks.empty() ? std::string("none (decoded on the CPU)") : blocks));
                // Профиль кадра: FIRE2D_PROFILE=1 - отчёт каждые 120 кадров, =N - каждые N.
                if (const char* prof = std::getenv("FIRE2D_PROFILE"); prof && *prof && *prof != '0') {
                    auto& p = FrameProfiler::Instance();
                    if (const int n = std::atoi(prof); n > 1) p.reportInterval = n;
                    p.SetEnabled(true);
                    FIRE2D_INFO("Frame profiler on (FIRE2D_PROFILE): report every " +
                                std::to_string(p.reportInterval) + " frames");
                }
                break;
            }
            m_Device.reset();
        }
        FIRE2D_WARN(std::string("Render backend ") + BackendName(api) + " unavailable - trying the next one");
        m_GraphicsOutput.reset();
    }
    if (!m_Device) {
        // Окно/устройство не создались ни одним бэкендом (нет GLES-провайдера,
        // RDP, нет ANGLE DLL, нет D3D12). Дальше идти нельзя.
        FIRE2D_ERROR("Application init aborted: no render backend could start");
        return false;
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
            if (!m_Rendering) RenderOnly();
        });
    }

    // Геймпады: свои HID-драйверы (потоки устройств), XInput, GLFW.
    Input::detail::InitGamepads();

    FIRE2D_INFO("Fire2D Application initialized");
    // RHI-provided time source - на backend'ах с accurate present timestamps
    // (D3D11/Vulkan/GLX Linux) даёт display-anchored время, на fallback'ах
    // (текущий GLES3 Windows) - std::chrono::steady_clock. См. IRenderDevice::
    // GetTime и DeviceFeature::AccuratePresentTime.
    m_AppStartTime    = m_Device->GetTime();
    m_TotalDtReturned = 0.0;

    // Frame cap из WindowDesc (0 = unlimited). Runtime через SetTargetFps.
    m_TargetFps    = m_PendingDesc.targetFps > 0 ? m_PendingDesc.targetFps : 0;
    m_FrameCapInit = false;

    // Refresh rate для dt-snap выбирает платформенный window backend с учётом
    // WindowDesc::monitor. 0 (некоторые Linux/VRR setups) → snap disabled.
    m_RefreshRate = m_GraphicsOutput->RefreshRate();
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
#ifdef __ANDROID__
    Platform::detail::SetAndroidApplication(this);
#endif
    return true;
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
    // Карта теней (атлас + пустая) - тоже до device.
    m_ShadowPass.Invalidate();
    m_Bloom.Invalidate();
    m_GradingLut.Invalidate();
    m_Fog.Invalidate();
    m_LensFlare.Invalidate();
    m_DepthNormals.Invalidate();
    m_AmbientOcclusion.Invalidate();
    Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
    Graphics::ResetShadowMaps();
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
    if (auto* output = GetWindowGraphicsOutput()) {
        const bool fs = output->IsFullscreen();
        if (fs != m_WasFullscreen) {
            m_WasFullscreen      = fs;
            m_VsyncOverrideLatch = false;
            m_FastFrameStreak    = 0;
            m_FrameCapInit       = false;   // ре-анкор pacing-сетки (present path сменился)
        }

        if (!m_VsyncOverrideLatch && output->IsVSync() &&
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
    } else if (auto* output = GetWindowGraphicsOutput(); output && m_TargetInterval > 0.0) {
        const VsyncMode mode = output->GetVsyncMode();
        if (mode == VsyncMode::Software) {
            paceInterval = m_TargetInterval;
        } else if (mode == VsyncMode::Hardware &&
                   (!output->IsFullscreen() || m_VsyncOverrideLatch)) {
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
        const auto* output = GetWindowGraphicsOutput();
        const bool vblankLocked =
            output && m_TargetFps == 0 &&
            output->GetVsyncMode() == VsyncMode::Hardware &&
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
    Time::SetFrameCount(Time::FrameCount() + 1);
    // Передаём dt в GraphicsContext, чтобы Shader::Bind мог заполнить
    // u_DeltaTime в EngineConstants UBO.
    Graphics::SetFrameDeltaTime(dt);

    // Hot-reload шейдеров - дросселено внутри (полл раз в 0.5s), no-op
    // если EnableShaderHotReload не был вызван пользователем.
    m_Assets.TickHotReload();

    Input::detail::BeginFrame();

    if (auto* output = GetWindowGraphicsOutput(); output && !output->PollEvents()) {
        m_Running = false;
#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif
        return;
    }
    std::vector<std::function<void()>> mainThreadTasks;
    {
        std::lock_guard lock(m_MainThreadTasksMutex);
        mainThreadTasks.swap(m_MainThreadTasks);
    }
    for (auto& task : mainThreadTasks) task();

    // Геймпады - после событий graphics output (backend узнаёт о подключениях в PollEvents).
    Input::detail::UpdateGamepads(dt);
    Input::detail::UpdateActions(dt);

    // Tween advance - раньше Scene::Update, чтобы tweened-значения
    // (position/color/etc) были актуальны на момент пользовательских OnUpdate.
    Animation::TweenManager::Instance().Tick(dt);
    m_Audio.Update();   // ядра ресемплера, заказанные миксом (pitch шин)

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
    // Предел догона (Time::MaximumDeltaTime): длинный кадр не прогоняет
    // пачку fixed-step'ов, игра на нём отстаёт от wall-clock.
    const float maxDt = Time::MaximumDeltaTime();
    if (maxDt > 0.0f && accumDt > maxDt) {
        accumDt = maxDt;
    }
    m_FixedAccum += accumDt;
    {
    FIRE2D_PROFILE_CPU_SCOPE("Update");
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
    }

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

void Application::RenderOnly() {
    if (m_Rendering) return;     // resize re-entry guard - остаётся в Application
    m_Rendering = true;

    // Вся оркестрация кадра делегирована Render::RenderPipeline (камеры, target-RT,
    // post, present, MainCamera save/restore). Application лишь собирает borrowed-
    // ресурсы в context + платформенный SwapBuffers. ServicePendingCapture фаерит
    // pipeline через host РОВНО перед этим возвратом (перед swap).
    Render::RenderFrameContext ctx;
    ctx.device         = m_Device.get();
    ctx.scene          = m_Scene.get();
    ctx.screenW        = m_GraphicsOutput->Width();
    ctx.screenH        = m_GraphicsOutput->Height();
    if (m_RenderResolution.IsFixed()) {
        ctx.renderW = m_RenderResolution.width;
        ctx.renderH = m_RenderResolution.height;
    }
    ctx.postStack      = &m_PostStack;
    ctx.postFxMask     = &m_PostFxMask;
    ctx.sceneColorGrab = &m_SceneColorGrab;
    ctx.depthGrab      = &m_DepthGrab;
    ctx.shadowPass     = &m_ShadowPass;
    ctx.bloom          = &m_Bloom;
    ctx.gradingLut     = &m_GradingLut;
    ctx.fog            = &m_Fog;
    ctx.lensFlare      = &m_LensFlare;
    ctx.depthNormals   = &m_DepthNormals;
    ctx.ambientOcclusion = &m_AmbientOcclusion;
    ctx.host           = this;
    {
        FIRE2D_PROFILE_SCOPE("Render");
        m_Pipeline.Render(ctx);
    }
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

void Application::ServicePendingCapture() {
    if (!m_PendingCapture || !m_Device || !m_GraphicsOutput) return;
    // Срабатывает РОВНО перед SwapBuffers: backbuffer (FBO 0) держит финальный
    // презентованный кадр (включая post-fx + OETF). One-shot - забираем callback.
    auto cb = std::move(m_PendingCapture);
    m_PendingCapture = nullptr;
    const uint32_t W = m_GraphicsOutput->Width();
    const uint32_t H = m_GraphicsOutput->Height();
    Graphics::PixelReadback r;
    if (W == 0 || H == 0) { cb(r); return; }   // ok=false
    r.pixels.resize(static_cast<std::size_t>(W) * H * 4);
    m_Device->ReadPixelsRGBA8(0, 0, W, H, r.pixels.data());  // FBO 0 bound на этой точке
    if (m_Device->IsYFlipped()) IO::FlipPixelsY(r.pixels.data(), W, H, 4);
    r.width = W; r.height = H; r.ok = true;
    cb(r);
}

bool Application::EnsureSceneRT(uint32_t w, uint32_t h, RHI::PixelFormat colorFmt,
                               bool hasStencil) {
    if (w == 0 || h == 0) return false;
    // Фиксированное внутреннее разрешение с целым масштабом (Integer) - Nearest:
    // present кладёт ровно k x k пикселей на тексель. Fit/Stretch масштабируют на
    // нецелое - там present делает sharp bilinear, ему нужен Linear.
    const bool nearest = m_RenderResolution.IsFixed()
                      && m_RenderResolution.scaling == Render::PresentScaling::Integer;
    if (m_SceneRT && m_SceneRT->Width() == w && m_SceneRT->Height() == h
        && m_SceneRTFmt == colorFmt && m_SceneRTHasStencil == hasStencil
        && m_SceneRTNearest == nearest) {
        return true;
    }
    // Пересоздаём scene-RT - mask держит ЗАИМСТВОВАННЫЙ stencil RB старого RT,
    // инвалидируем до его уничтожения (иначе dangling RB-handle). Grab - pooled
    // RT размера scene-RT, тоже сбрасываем на resize/смене формата.
    m_PostFxMask.Invalidate();
    m_SceneColorGrab.Invalidate();
    m_DepthGrab.Invalidate();

    Graphics::RenderTextureOptions o;
    o.colorFormat = colorFmt;                      // linear → RGBA8_SRGB; non-linear+post → RGBA8
    o.hasDepth    = true;                          // паритет с backbuffer (depth clear)
    o.hasStencil  = hasStencil;                    // occluder mask пишет stencil-бит в scene-проходе
    o.sampleCount = 1;                             // non-MSAA: избегаем флаки sRGB-MSAA (TODO MSAA)
    o.filter      = nearest                        // present 1:1 (Linear==Nearest на integer-
                  ? RHI::TextureFilter::Nearest    // aligned), но stage-0 post (рефракция/blur)
                  : RHI::TextureFilter::Linear;    // сэмплит со смещением - Linear интерполирует
    o.debugName   = "EngineSceneRT";
    m_SceneRT = Graphics::RenderTexture::Create(w, h, o);
    if (m_SceneRT) {
        m_SceneRTFmt        = colorFmt;
        m_SceneRTHasStencil = hasStencil;
        m_SceneRTNearest    = nearest;
    } else {
        FIRE2D_WARN("Application: sceneRT creation failed - fallback на прямой backbuffer");
    }
    return m_SceneRT != nullptr;
}

void Application::PresentFrame(const Graphics::PostProcessResult& result) {
    // Финальный проход - движковый built-in FinalPost (HLSL → Fire2DShaderc →
    // мульти-таргет .fgs); что он делает, решают keyword'ы: _SHARP_UPSCALE,
    // _COLOR_GRADING, _BLOOM, _LINEAR_TO_SRGB. Без них - копия.
    if (!m_PresentMat) {
        auto shader = Graphics::BuiltinShaders::FinalPost();
        if (!shader) {
            FIRE2D_ERROR("Application: built-in FinalPost shader unavailable");
            return;
        }
        m_PresentMat  = std::make_shared<Graphics::Material>(shader);
        m_PresentMesh = Graphics::Primitives::Quad(
            Rect{ -1.0f, -1.0f, 2.0f, 2.0f }, Fire2D::Color::White());
        m_PresentMesh->SetMaterial(m_PresentMat);
    }
    if (!m_PresentMat || !m_PresentMesh || !result.texture) return;
    auto keyword = [this](const char* name, bool on) {
        if (on) m_PresentMat->EnableKeyword(name);
        else    m_PresentMat->DisableKeyword(name);
    };

    // Фиксированное разрешение: кадр ложится в present-rect, вокруг - чёрные
    // поля (backbuffer чистим целиком: окно могло сменить размер).
    const uint32_t winW = m_GraphicsOutput->Width();
    const uint32_t winH = m_GraphicsOutput->Height();
    m_PresentViewport = { 0, 0, (int32_t)winW, (int32_t)winH };
    if (m_RenderResolution.IsFixed()) {
        m_PresentViewport = Render::ComputePresentViewport(
            result.texture->Width(), result.texture->Height(), winW, winH,
            m_RenderResolution.scaling);
        m_Device->SetClearColor(Fire2D::Color::Black());
        m_Device->Clear(RHI::ClearFlag_Color);
        if (m_PresentViewport.width <= 0 || m_PresentViewport.height <= 0) return;
        m_Device->SetViewport(m_PresentViewport);
    }

    m_PresentMat->SetTexture("_MainTex", result.texture, 0);
    // linear -> sRGB нужен ТОЛЬКО если сэмпл финальной текстуры linear
    // (result.isLinear) И backbuffer НЕ кодирует аппаратно (GLES3/WebGL2).
    // Non-linear post-цепочка отдаёт уже gamma-space значения → копия 1:1.
    keyword("_LINEAR_TO_SRGB", result.isLinear && !m_Device->IsFeatureSupported(RHI::DeviceFeature::SrgbBackbuffer));
    // Fit/Stretch - нецелый масштаб: sharp bilinear (пиксели одного размера и
    // чёткие, переход в один пиксель на стыке). Integer и обычный путь - как есть.
    const bool sharp = m_RenderResolution.IsFixed()
                    && m_RenderResolution.scaling != Render::PresentScaling::Integer;
    keyword("_SHARP_UPSCALE", sharp);
    if (sharp) {
        const float tw = (float)result.texture->Width();
        const float th = (float)result.texture->Height();
        m_PresentMat->SetVec4("_SharpTexel", { tw, th,
                                               std::max(1.0f, (float)m_PresentViewport.width  / tw),
                                               std::max(1.0f, (float)m_PresentViewport.height / th) });
    }
    // Финальная обработка HDR-кадра камеры (экспозиция + LUT, bloom) - только для
    // линейного кадра; иначе проход остаётся копией.
    Graphics::ApplyFinalGrading(*m_PresentMat, result.isLinear ? result.volumes : nullptr,
                                result.isLinear ? result.bloom : nullptr,
                                result.isLinear ? result.lut : nullptr);
    m_PresentMesh->Draw();
    if (m_RenderResolution.IsFixed())
        m_Device->SetViewport({ 0, 0, (int32_t)winW, (int32_t)winH });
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

void Application::PostToMainThread(std::function<void()> task) {
    if (!task) return;
    std::lock_guard lock(m_MainThreadTasksMutex);
    m_MainThreadTasks.push_back(std::move(task));
}

void Application::SetTargetFps(int fps) {
    m_TargetFps    = fps > 0 ? fps : 0;
    m_FrameCapInit = false; // reset accumulator, следующий Frame() re-init
    UpdateTargetInterval(); // dt-snap re-anchor (priority: targetFps > refresh)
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

    // Часы кадров - с первого кадра: время OnInit (загрузка) не попадает в dt
    // первого кадра (иначе он прогонял бы пачку fixed-step'ов за загрузку).
    m_AppStartTime    = m_Device->GetTime();
    m_TotalDtReturned = 0.0;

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
