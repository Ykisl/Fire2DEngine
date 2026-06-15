#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Graphics/PostProcess/PostFxMask.h"
#include "Fire2D/Graphics/SceneColorGrab.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Platform/Window.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/Scene.h"

#include <memory>
#include <string>

namespace Fire2D {

namespace Graphics { class RenderTexture; class Material; class Mesh; }


// Application - инфраструктура: окно, RHI, game-loop.
// Активная сцена - унаследованный Scene с override OnLoad().
//
// Паттерн:
//   class GameScene : public Fire2D::Scene {
//       void OnLoad() override {
//           clearColor = { 0.05f, 0.05f, 0.1f, 1.0f };
//           auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
//           cam->MakeMain();
//           Instantiate<Player>();
//       }
//   };
//
//   class Game : public Fire2D::Application {
//       void OnInit() override {
//           LoadScene(std::make_unique<GameScene>());
//       }
//   };
class FIRE2D_EXPORT Application {
public:
    explicit Application(const WindowDesc& desc = {});
    virtual ~Application();

    Application(const Application&)            = delete;
    Application& operator=(const Application&) = delete;

    void Run();

    // --- Lifecycle hooks ----------------------------------------------------
    // OnPreInit вызывается ДО создания Window/RHI/Audio. Получает mutable
    // WindowDesc - здесь читай user settings (settings.ini, JSON, ...) и
    // подменяй width/height/fullscreen/vsync/title. После выхода из hook'а
    // Application создаёт окно с финальным desc и зовёт OnInit.
    virtual void OnPreInit(WindowDesc& /*desc*/) {}

    // OnInit вызывается ПОСЛЕ создания Window/RHI/AssetManager/Audio - здесь
    // обычно LoadScene и любые SetXxx над Window/Audio (in-game menu).
    virtual void OnInit()     {}
    virtual void OnRender()   {} // инфраструктурный оверлей (ImGui); обычно не нужен
    virtual void OnShutdown() {}

    // --- Сцена --------------------------------------------------------------
    // Сменить активную сцену. Смена выполняется в конце кадра (или сразу,
    // если вызвано из OnInit до первого кадра).
    void LoadScene(std::unique_ptr<Scene> scene);

    Scene& GetScene() { return *m_Scene; }

    // Shortcut: Instantiate в текущей сцене.
    template<typename T = GameObject, typename... Args>
    T* Instantiate(Args&&... args) {
        return m_Scene->Instantiate<T>(std::forward<Args>(args)...);
    }

    // --- Фиксированный шаг --------------------------------------------------
    // Тонкая оболочка над Fire2D::Time::SetFixedDeltaTime / FixedDeltaTime.
    // Сохранена для backward-compat; новый код может звать `Time::SetFixedDeltaTime`
    // напрямую (короче и не требует ссылки на Application).
    void  SetFixedStep(float dt);
    float FixedStep() const;

    // --- Frame pacing -------------------------------------------------------
    // Target FPS cap. 0 = unlimited (по умолч.; vsync-driven если vsync=true).
    // Sleep + busy-wait в начале каждого Frame() до целевого present-time.
    // dt замеряется ПОСЛЕ wait'а, так что game-code видит уже capped dt.
    // При hitch'е (debug pause, breakpoint) - re-sync, не догоняем frame
    // burst'ом.
    void SetTargetFps(int fps);
    int  TargetFps() const { return m_TargetFps; }

    // Текущий pacing/dt-snap интервал (сек): explicit targetFps, иначе
    // monitor refresh, иначе 0 (pacing и snap выключены). Полезно для
    // диагностики: == 0 означает что refresh не определился и software-
    // vsync fallback не работает.
    double TargetInterval() const { return m_TargetInterval; }

    // Диагностика frame pacing'а (полевая телеметрия):
    //   SoftPacingActive  - применялся ли software-wait в последнем Frame()
    //   VsyncOverrideLatched - задетекчен драйверный форс vsync-off
    bool SoftPacingActive()     const { return m_PacingActiveDiag; }
    bool VsyncOverrideLatched() const { return m_VsyncOverrideLatch; }

    // --- Прочее -------------------------------------------------------------
    Window&             GetWindow() { return *m_Window; }
    RHI::IRenderDevice& GetDevice() { return *m_Device; }
    AssetManager&       GetAssets() { return m_Assets; }
    AudioEngine&        GetAudio()  { return m_Audio; }

    // --- Пути файловой системы (Unity Application.*Path-аналоги) -------------
    // identity (company/product) ставится автоматически из WindowDesc в
    // InitInfrastructure. Тонкие обёртки над Fire2D::Platform - можно звать и
    // их напрямую (напр. из тула без Application).
    const std::string& PersistentDataPath() const;   // сейвы/настройки, persists
    const std::string& DataPath() const;              // каталог exe (рядом ассеты)
    const std::string& TemporaryCachePath() const;    // temp/cache

    // --- Post-processing (game-level fullscreen эффекты) --------------------
    // Стек fullscreen post-эффектов, прогоняемый между рендером сцены и
    // present'ом (ping-pong RT, единый OETF-барьер на present). Активные
    // эффекты ФОРСЯТ scene→RT путь даже при выключенном linear-пайплайне.
    // Пост-шейдеры используют passthrough clip-space VS (#include "PostFx.hlsli")
    // и built-in u_InvViewProj для screen→world (вода и т.п.).
    //
    // ВАЖНО: добавляй эффекты в Scene::OnLoad (GetApplication()->AddPostEffect),
    // НЕ в Application::OnInit - первый swap сцены чистит стек
    // (ApplyPendingSceneSwap → m_PostStack.Clear()), эффект из OnInit пропадёт.
    Graphics::PostProcessStack& PostProcess() { return m_PostStack; }

    // Shortcut: обернуть материал в MaterialEffect и добавить в стек. Возвращает
    // эффект (nullptr если mat == nullptr) - game-code ставит per-frame uniform'ы
    // через effect->material(). Зови из Scene::OnLoad (см. PostProcess() выше).
    Graphics::MaterialEffect* AddPostEffect(std::shared_ptr<Graphics::Material> mat,
                                            std::string name = {}) {
        return m_PostStack.Add(std::move(mat), std::move(name));
    }
    void ClearPostEffects() { m_PostStack.Clear(); }

private:
    void Frame();
    void RenderOnly();
    void ApplyPendingSceneSwap(); // выгрузить старую, загрузить новую
    static void EmscriptenFrameThunk(void* self);

    // Инициализация инфраструктуры (Window/RHI/Audio/Scene). Вызывается
    // из Run() после OnPreInit'а - это позволяет hook'у поменять WindowDesc.
    void InitInfrastructure();

    WindowDesc                          m_PendingDesc;  // переданный в constructor + OnPreInit
    bool                                m_InfraReady = false;

    std::unique_ptr<Window>             m_Window;
    std::unique_ptr<RHI::IRenderDevice> m_Device;
    AssetManager                        m_Assets;       // кэш ассетов
    AudioEngine                         m_Audio;        // звуковой движок
    std::unique_ptr<Scene>              m_Scene;        // активная сцена
    std::unique_ptr<Scene>              m_PendingScene; // сцена, которая заменит активную в конце кадра

    // --- Linear color pipeline present (Graphics::ColorPipeline) ----------
    // Когда linear-пайплайн включён: сцена рисуется в sRGB8 RT (linear blend
    // + перцептуальная 8-бит точность), затем present-pass с OETF копирует в
    // backbuffer. Lazy-init на первом linear-кадре; RT пересоздаётся на ресайз.
    // Toggle OFF (default) → ветка не активируется, рендер прямо в backbuffer.
    // Кэш по (w, h, colorFmt) - пересоздаётся при изменении любого. Формат
    // параметризован: linear-путь даёт RGBA8_SRGB, non-linear+post - RGBA8.
    // hasStencil: добавить depth24-stencil8 к scene-RT (нужно для post-fx
    // occluder mask - помеченные draw'ы пишут occluder-бит в scene-проходе).
    // Входит в cache-ключ: переключение post on/off пересоздаёт RT (и
    // инвалидирует mask, делящий его stencil RB).
    bool EnsureSceneRT(uint32_t w, uint32_t h, RHI::PixelFormat colorFmt,
                       bool hasStencil);
    // Present-проход: блит финальной текстуры в backbuffer. OETF берётся из
    // ДАННЫХ, не из допущения: applyOetf = result.isLinear &&
    // !BackbufferIsSrgbEncoded() (linear-сэмпл → кодируем; иначе копия 1:1).
    void PresentFrame(const Graphics::PostProcessResult& result);
    std::shared_ptr<Graphics::RenderTexture> m_SceneRT;
    RHI::PixelFormat                         m_SceneRTFmt = RHI::PixelFormat::RGBA8_SRGB;
    bool                                     m_SceneRTHasStencil = false;  // часть cache-ключа
    std::shared_ptr<Graphics::Material>      m_PresentMat;
    std::unique_ptr<Graphics::Mesh>          m_PresentMesh;

    // Стек game-level post-эффектов (см. PostProcess()/AddPostEffect выше).
    Graphics::PostProcessStack               m_PostStack;
    // Производитель post-fx occluder mask (R8 из stencil-меток scene-RT).
    // Инвалидируется при пересоздании scene-RT (держит заимствованный RB).
    Graphics::PostFxMask                     m_PostFxMask;
    // Snapshot opaque-цвета (refraction / _SceneColor). Pooled RT, инвалидируется
    // при пересоздании scene-RT (resize/формат).
    Graphics::SceneColorGrab                 m_SceneColorGrab;

    // Пересчёт m_TargetInterval после изменения m_TargetFps / refresh detection.
    void UpdateTargetInterval();

    // m_FixedStep удалён - single source of truth теперь Time::FixedDeltaTime().
    float  m_FixedAccum = 0.0f;
    bool   m_Running    = true;
    bool   m_Rendering  = false;

    // Frame cap state (см. SetTargetFps).
    int    m_TargetFps      = 0;
    double m_NextFramePoint = 0.0;
    bool   m_FrameCapInit   = false;
    double m_SleepMargin    = 0.0015;   // адаптивная busy-wait зона pacing'а

    // Детект драйверного vsync-override (панель NVIDIA/AMD "Vsync Off").
    // В windowed software-vsync активен всегда (DWM-путь); в fullscreen
    // драйверу доверяем, но если vsync запрошен, а wall-clock интервалы
    // между кадрами стабильно короче половины refresh'а - swap не блокирует
    // → латчим software pacing до смены оконного режима.
    double m_LastFrameWall      = 0.0;
    int    m_FastFrameStreak    = 0;
    bool   m_VsyncOverrideLatch = false;
    bool   m_WasFullscreen      = false;
    bool   m_PacingActiveDiag   = false;   // телеметрия: pacing в посл. Frame

    // ─── Refresh-anchored dt snap ──────────────────────────────────────────
    // На OpenGL нет portable present timing API (как DXGI на D3D / Metal /
    // VK_GOOGLE_display_timing). std::chrono::steady_clock измеряет CPU time
    // которое jитерится ±1-2ms от OS scheduler'а и driver buffering'а - это
    // даёт visible micro-jitter в dt-driven motion (player.pos += vel * dt в
    // OnUpdate, camera follow, parallax). DXGI же даёт VBLANK-anchored dt
    // exactly 1/refresh - поэтому Unity на D3D backend'е такой ровный.
    //
    // Workaround: знаем refresh rate монитора (через GLFW), snap'аем raw dt
    // к ближайшему N*targetInterval если в пределах tolerance. CARRY drift
    // через rawDt = realElapsed - totalReturned - это гарантирует что сумма
    // возвращённых dt сходится к реальному wall-clock. **Таймеры не плывут:**
    // 5-секундный cooldown через accum += dt сработает ровно через 5 секунд,
    // даже если отдельные кадры были snap'нуты.
    //
    // При frame drop (раз в 100 кадров 33ms вместо 16.67ms) snap к 2x targetInterval
    // даёт точно 33.33ms - frame drop корректно представлен как двойной шаг.
    //
    // При VRR / некорректно detected refresh - snap не применяется (n=0 либо
    // tolerance overflow), raw dt возвращается как есть.
    double m_RefreshRate     = 0.0;  // Hz, detected из GLFW при InitInfrastructure
    double m_TargetInterval  = 0.0;  // 1/refreshRate; 0 = snap отключён
    double m_AppStartTime    = 0.0;  // m_Device->GetTime() в InitInfrastructure
    double m_TotalDtReturned = 0.0;  // сумма всех возвращённых dt с старта
};

} // namespace Fire2D
