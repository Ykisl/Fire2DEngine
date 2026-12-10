#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"
#include "Fire2D/Graphics/PostProcess/BloomRenderer.h"
#include "Fire2D/Graphics/PostProcess/ColorGradingLutRenderer.h"
#include "Fire2D/Graphics/LensFlareRenderer.h"
#include "Fire2D/Graphics/PostProcess/PostFxMask.h"
#include "Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h"
#include "Fire2D/Graphics/SceneColorGrab.h"
#include "Fire2D/Graphics/DepthGrab.h"
#include "Fire2D/Render/DepthNormalsPass.h"
#include "Fire2D/Render/ShadowPass.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Graphics/ReadbackResult.h"
#include "Fire2D/Platform/Window.h"
#include "Fire2D/Render/IRenderHost.h"
#include "Fire2D/Render/RenderPipeline.h"
#include "Fire2D/Render/RenderResolution.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/Scene.h"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Fire2D {

namespace Graphics { class RenderTexture; class Material; class Mesh; }


// Application - инфраструктура: окно, RHI, game-loop.
// Активная сцена - унаследованный Scene с override OnLoad().
//
// Паттерн:
//   class GameScene : public Fire2D::Scene {
//       void OnLoad() override {
//           auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
//           cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };  // фон экрана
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
class FIRE2D_EXPORT Application : public Render::IRenderHost {
public:
    explicit Application(const WindowDesc& desc = {});
    virtual ~Application();

    Application(const Application&)            = delete;
    Application& operator=(const Application&) = delete;

    // true = окно/RHI/аудио созданы и главный цикл прошёл штатно.
    // false = инфраструктура не поднялась (нет GLES-контекста: драйвер без
    // WGL_ARB_create_context_es2_profile / RDP / нет ANGLE DLL). В этом случае
    // OnInit не вызывается - приложение может выйти с ненулевым кодом.
    bool Run();

    // Завершить приложение, как закрытием окна: текущий кадр доигрывается,
    // затем Run() возвращается (перед этим - OnShutdown). Для пункта меню
    // "Выход" и для тулов/тестов, которые работают заданное число кадров.
    void Quit();
    bool IsQuitting() const { return !m_Running; }

    // --- Lifecycle hooks ----------------------------------------------------
    // OnPreInit вызывается ДО создания GraphicsOutput/RHI/Audio. Получает mutable
    // WindowDesc - здесь читай user settings (settings.ini, JSON, ...) и
    // подменяй width/height/fullscreen/vsync/title. После выхода из hook'а
    // Application создаёт окно с финальным desc и зовёт OnInit.
    virtual void OnPreInit(WindowDesc& /*desc*/) {}

    // OnInit вызывается ПОСЛЕ создания GraphicsOutput/RHI/AssetManager/Audio - здесь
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

    // --- Фиксированное внутреннее разрешение (pixel-art / ретро) ------------
    // Экранная камера рисует сцену (и post-fx) в RT ровно width x height
    // пикселей (Nearest), present масштабирует его в окно по scaling, остаток
    // окна - чёрные поля (Unity Pixel Perfect Camera / Godot viewport stretch).
    // 0 x 0 = выключено (по умолч.): сцена в разрешении окна. Оверлей OnRender
    // рисуется в тот же RT, т.е. тоже во внутреннем разрешении.
    void SetRenderResolution(uint32_t width, uint32_t height,
                             Render::PresentScaling scaling = Render::PresentScaling::Integer) {
        m_RenderResolution = { width, height, scaling };
    }
    const Render::RenderResolution& GetRenderResolution() const { return m_RenderResolution; }
    // Куда лёг последний кадр в окне (пиксели окна, bottom-left origin) - для
    // перевода координат мыши во внутреннее разрешение. Весь backbuffer, если
    // фиксированное разрешение выключено.
    RHI::Viewport PresentViewport() const { return m_PresentViewport; }

    // Поставить callback в очередь главного игрового потока. Из Java/JNI и
    // worker thread'ов нельзя напрямую менять Scene; задача выполнится в Frame.
    void PostToMainThread(std::function<void()> task);

    // --- Прочее -------------------------------------------------------------
    IGraphicsOutput& GetGraphicsOutput() { return *m_GraphicsOutput; }
    IWindowGraphicsOutput* GetWindowGraphicsOutput() {
        if (!m_GraphicsOutput ||
            !m_GraphicsOutput->IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::WindowEvents))
            return nullptr;
        return static_cast<IWindowGraphicsOutput*>(m_GraphicsOutput.get());
    }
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

    // Project-callable скриншот ПРЕЗЕНТОВАННОГО кадра (со всем post-fx). Движок
    // САМ скриншоты не делает - проект решает когда/нужно ли (свой хоткей и т.п.).
    // One-shot: захватывает СЛЕДУЮЩИЙ полностью отрисованный present-кадр в RGBA8
    // top-down и отдаёт в callback (в конце того кадра, перед swap). Повторный
    // вызов до срабатывания перезаписывает запрос. Для скриншота того, что ты сам
    // отрисовал в RenderTexture - RenderTexture::SavePNG.
    void CaptureBackbuffer(std::function<void(const Graphics::PixelReadback&)> onCaptured) {
        m_PendingCapture = std::move(onCaptured);
    }

private:
    void Frame();
    void RenderOnly();              // собирает RenderFrameContext + m_Pipeline.Render() + SwapBuffers
    void ApplyPendingSceneSwap(); // выгрузить старую, загрузить новую

    // --- Render::IRenderHost (pipeline вызывает; реализации - см. ниже/.cpp) ---
    bool EnsureSceneRT(uint32_t w, uint32_t h,
                       RHI::PixelFormat fmt, bool hasStencil) override;
    Graphics::RenderTexture* SceneRT()    const override { return m_SceneRT.get(); }
    RHI::PixelFormat         SceneRTFmt() const override { return m_SceneRTFmt; }
    void PresentFrame(const Graphics::PostProcessResult& result) override;
    void DrawOverlay() override { OnRender(); }
    void ServicePendingCapture() override;   // обслуживает m_PendingCapture перед SwapBuffers
    static void EmscriptenFrameThunk(void* self);

    // Инициализация инфраструктуры (GraphicsOutput/RHI/Audio/Scene). Вызывается
    // из Run() после OnPreInit'а - это позволяет hook'у поменять WindowDesc.
    bool InitInfrastructure();

    WindowDesc                          m_PendingDesc;  // переданный в constructor + OnPreInit
    bool                                m_InfraReady = false;
    bool                                m_ShutdownCalled = false; // OnShutdown уже вызван (в конце Run)

    std::function<void(const Graphics::PixelReadback&)> m_PendingCapture; // CaptureBackbuffer one-shot
    std::mutex                              m_MainThreadTasksMutex;
    std::vector<std::function<void()>>      m_MainThreadTasks;
    Render::RenderPipeline              m_Pipeline;     // владеет оркестрацией кадра (см. RenderOnly)

    std::unique_ptr<IGraphicsOutput>    m_GraphicsOutput;
    std::unique_ptr<RHI::IRenderDevice> m_Device;
    AssetManager                        m_Assets;       // кэш ассетов
    AudioEngine                         m_Audio;        // звуковой движок
    std::unique_ptr<Scene>              m_Scene;        // активная сцена
    std::unique_ptr<Scene>              m_PendingScene; // сцена, которая заменит активную в конце кадра

    // --- Linear color pipeline present (Graphics::ColorPipeline) ----------
    // EnsureSceneRT / PresentFrame объявлены выше как Render::IRenderHost-
    // overrides (pipeline зовёт их через host). Семантика:
    // - EnsureSceneRT: linear → сцена в sRGB8 RT (linear blend + перцептуальная
    //   8-бит точность); кэш по (w,h,colorFmt,hasStencil), пересоздаётся на
    //   resize/смену формата (+ инвалидирует mask/grab, делящие его RB).
    //   hasStencil: depth24-stencil8 для post-fx occluder mask.
    // - PresentFrame: блит финальной текстуры в backbuffer; OETF из ДАННЫХ
    //   (applyOetf = result.isLinear && !IsFeatureSupported(DeviceFeature::SrgbBackbuffer)).
    std::shared_ptr<Graphics::RenderTexture> m_SceneRT;
    RHI::PixelFormat                         m_SceneRTFmt = RHI::PixelFormat::RGBA8_SRGB;
    bool                                     m_SceneRTHasStencil = false;  // часть cache-ключа
    bool                                     m_SceneRTNearest = false;     // часть cache-ключа
    Render::RenderResolution                 m_RenderResolution;           // SetRenderResolution
    RHI::Viewport                            m_PresentViewport;            // последний present-rect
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
    // Snapshot opaque-depth (_CameraDepthTexture). Pooled depth-texture RT,
    // инвалидируется при пересоздании scene-RT.
    Graphics::DepthGrab                      m_DepthGrab;
    // Карта теней кадра (атлас каскадов направленного света), до камер.
    Render::ShadowPass                       m_ShadowPass;
    // Ореол HDR-кадра (override Bloom объёмов камеры) - цепочка RT.
    Graphics::BloomRenderer                  m_Bloom;
    // LUT цветокоррекции (override'ы ColorAdjustments / Tonemapping) для FinalPost.
    Graphics::ColorGradingLutRenderer        m_GradingLut;
    // Объёмный туман (override VolumetricFog) - первым эффектом пост-обработки.
    Graphics::VolumetricFogRenderer          m_Fog;
    // Блики в объективе (компоненты LensFlare) - после пост-обработки, до bloom.
    Graphics::LensFlareRenderer              m_LensFlare;
    // Экранный AO (override AmbientOcclusion): глубина+нормали до opaque и GTAO.
    Render::DepthNormalsPass                 m_DepthNormals;
    Graphics::AmbientOcclusionRenderer       m_AmbientOcclusion;

    // Пересчёт m_TargetInterval после изменения m_TargetFps / refresh detection.
    void UpdateTargetInterval();

    // m_FixedStep удалён - single source of truth теперь Time::FixedDeltaTime().
    float  m_FixedAccum = 0.0f;
    bool   m_Running    = true;
    bool   m_Rendering  = false;
    bool   m_GraphicsOutputShown = false;   // окно показано после первого кадра (WindowDesc::visible)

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
    // Workaround: знаем refresh rate монитора (через Window), snap'аем raw dt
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
    double m_RefreshRate     = 0.0;  // Hz, detected через Window при InitInfrastructure
    double m_TargetInterval  = 0.0;  // 1/refreshRate; 0 = snap отключён
    double m_AppStartTime    = 0.0;  // m_Device->GetTime() в InitInfrastructure
    double m_TotalDtReturned = 0.0;  // сумма всех возвращённых dt с старта
};

} // namespace Fire2D
