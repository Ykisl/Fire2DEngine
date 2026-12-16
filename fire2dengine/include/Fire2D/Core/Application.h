#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/ApplicationEvent.h"
#include "Fire2D/Core/FixedStepAccumulator.h"
#include "Fire2D/Core/FramePacer.h"
#include "Fire2D/Core/MainThreadDispatcher.h"
#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Graphics/ReadbackResult.h"
#include "Fire2D/Platform/Window.h"
#include "Fire2D/Render/RenderResolution.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/SceneManager.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace Fire2D {

namespace Render { class RenderHost; }
namespace Graphics { class Material; }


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
class FIRE2D_EXPORT Application {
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
    // Once per simulation frame, after input polling and before all fixed steps.
    virtual void OnBeforeSceneUpdate() {}
    virtual void OnRender()   {} // инфраструктурный оверлей (ImGui); обычно не нужен
    virtual void OnShutdown() {}

    // В игровом потоке, до уведомления активных Behaviour. Потеря фокуса
    // сама по себе не останавливает симуляцию. На паузе GL может быть недоступен.
    virtual void OnApplicationPause(bool /*paused*/) {}
    virtual void OnApplicationFocus(bool /*focused*/) {}
    virtual void OnLowMemory() {}
    bool IsPaused() const { return m_Lifecycle.paused; }
    bool IsFocused() const { return m_Lifecycle.focused; }

    // --- Сцена --------------------------------------------------------------
    // Сменить активную сцену. Смена выполняется в конце кадра (или сразу,
    // если вызвано из OnInit до первого кадра).
    void LoadScene(std::unique_ptr<Scene> scene);

    SceneManager& Scenes() { return m_Scenes; }
    const SceneManager& Scenes() const { return m_Scenes; }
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
    int  TargetFps() const { return m_FramePacer.TargetFps(); }

    // Текущий pacing/dt-snap интервал (сек): explicit targetFps, иначе
    // monitor refresh, иначе 0 (pacing и snap выключены). Полезно для
    // диагностики: == 0 означает что refresh не определился и software-
    // vsync fallback не работает.
    double TargetInterval() const { return m_FramePacer.TargetInterval(); }

    // Диагностика frame pacing'а (полевая телеметрия):
    //   SoftPacingActive  - применялся ли software-wait в последнем Frame()
    //   VsyncOverrideLatched - задетекчен драйверный форс vsync-off
    bool SoftPacingActive()     const { return m_FramePacer.SoftPacingActive(); }
    bool VsyncOverrideLatched() const { return m_FramePacer.VsyncOverrideLatched(); }

    // --- Фиксированное внутреннее разрешение (pixel-art / ретро) ------------
    // Экранная камера рисует сцену (и post-fx) в RT ровно width x height
    // пикселей (Nearest), present масштабирует его в окно по scaling, остаток
    // окна - чёрные поля (Unity Pixel Perfect Camera / Godot viewport stretch).
    // 0 x 0 = выключено (по умолч.): сцена в разрешении окна. Оверлей OnRender
    // рисуется в тот же RT, т.е. тоже во внутреннем разрешении.
    void SetRenderResolution(uint32_t width, uint32_t height,
                             Render::PresentScaling scaling = Render::PresentScaling::Integer);
    const Render::RenderResolution& GetRenderResolution() const;
    // Куда лёг последний кадр в окне (пиксели окна, bottom-left origin) - для
    // перевода координат мыши во внутреннее разрешение. Весь backbuffer, если
    // фиксированное разрешение выключено.
    RHI::Viewport PresentViewport() const;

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
    // (ApplyPendingSceneSwap → ClearPostEffects()), эффект из OnInit пропадёт.
    Graphics::PostProcessStack& PostProcess();

    // Shortcut: обернуть материал в MaterialEffect и добавить в стек. Возвращает
    // эффект (nullptr если mat == nullptr) - game-code ставит per-frame uniform'ы
    // через effect->material(). Зови из Scene::OnLoad (см. PostProcess() выше).
    Graphics::MaterialEffect* AddPostEffect(std::shared_ptr<Graphics::Material> mat,
                                            std::string name = {}) {
        return PostProcess().Add(std::move(mat), std::move(name));
    }
    void ClearPostEffects() { PostProcess().Clear(); }

    // Project-callable скриншот ПРЕЗЕНТОВАННОГО кадра (со всем post-fx). Движок
    // САМ скриншоты не делает - проект решает когда/нужно ли (свой хоткей и т.п.).
    // One-shot: захватывает СЛЕДУЮЩИЙ полностью отрисованный present-кадр в RGBA8
    // top-down и отдаёт в callback (в конце того кадра, перед swap). Повторный
    // вызов до срабатывания перезаписывает запрос. Для скриншота того, что ты сам
    // отрисовал в RenderTexture - RenderTexture::SavePNG.
    void CaptureBackbuffer(std::function<void(const Graphics::PixelReadback&)> onCaptured);

private:
    void Frame();
    void HandleApplicationEvent(ApplicationEvent event);
    void UpdateScene(float dt);
    void RenderOnly();
    void ApplyPendingSceneSwap();
    static void EmscriptenFrameThunk(void* self);

    // Инициализация инфраструктуры (GraphicsOutput/RHI/Audio/Scene). Вызывается
    // из Run() после OnPreInit'а - это позволяет hook'у поменять WindowDesc.
    bool InitInfrastructure();

    WindowDesc                          m_PendingDesc;  // переданный в constructor + OnPreInit
    bool                                m_InfraReady = false;
    bool                                m_ShutdownCalled = false; // OnShutdown уже вызван (в конце Run)

    std::unique_ptr<IGraphicsOutput>    m_GraphicsOutput;
    std::unique_ptr<RHI::IRenderDevice> m_Device;
    AssetManager                        m_Assets;       // кэш ассетов
    AudioEngine                         m_Audio;        // звуковой движок
    std::unique_ptr<Scene>              m_Scene;        // активная сцена
    SceneManager                        m_Scenes;

    std::unique_ptr<Render::RenderHost> m_RenderHost;
    detail::FramePacer                  m_FramePacer;
    detail::FixedStepAccumulator        m_FixedStep;
    detail::MainThreadDispatcher        m_Dispatcher;
    detail::ApplicationLifecycle        m_Lifecycle;

    bool   m_Running    = true;
    bool   m_Rendering  = false;
    bool   m_GraphicsOutputShown = false;   // окно показано после первого кадра (WindowDesc::visible)
};

} // namespace Fire2D
