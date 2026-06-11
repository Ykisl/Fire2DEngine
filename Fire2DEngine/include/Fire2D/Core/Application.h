#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Platform/Window.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/Scene.h"

#include <memory>

namespace Fire2D {

// Application — инфраструктура: окно, RHI, game-loop.
// Активная сцена — унаследованный Scene с override OnLoad().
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
    // WindowDesc — здесь читай user settings (settings.ini, JSON, ...) и
    // подменяй width/height/fullscreen/vsync/title. После выхода из hook'а
    // Application создаёт окно с финальным desc и зовёт OnInit.
    virtual void OnPreInit(WindowDesc& /*desc*/) {}

    // OnInit вызывается ПОСЛЕ создания Window/RHI/AssetManager/Audio — здесь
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

    // --- Прочее -------------------------------------------------------------
    Window&             GetWindow() { return *m_Window; }
    RHI::IRenderDevice& GetDevice() { return *m_Device; }
    AssetManager&       GetAssets() { return m_Assets; }
    AudioEngine&        GetAudio()  { return m_Audio; }

private:
    void Frame();
    void RenderOnly();
    void ApplyPendingSceneSwap(); // выгрузить старую, загрузить новую
    static void EmscriptenFrameThunk(void* self);

    // Инициализация инфраструктуры (Window/RHI/Audio/Scene). Вызывается
    // из Run() после OnPreInit'а — это позволяет hook'у поменять WindowDesc.
    void InitInfrastructure();

    WindowDesc                          m_PendingDesc;  // переданный в constructor + OnPreInit
    bool                                m_InfraReady = false;

    std::unique_ptr<Window>             m_Window;
    std::unique_ptr<RHI::IRenderDevice> m_Device;
    AssetManager                        m_Assets;       // кэш ассетов
    AudioEngine                         m_Audio;        // звуковой движок
    std::unique_ptr<Scene>              m_Scene;        // активная сцена
    std::unique_ptr<Scene>              m_PendingScene; // сцена, которая заменит активную в конце кадра

    // m_FixedStep удалён — single source of truth теперь Time::FixedDeltaTime().
    float  m_FixedAccum = 0.0f;
    bool   m_Running    = true;
    bool   m_Rendering  = false;
    double m_LastTime   = 0.0;
};

} // namespace Fire2D
