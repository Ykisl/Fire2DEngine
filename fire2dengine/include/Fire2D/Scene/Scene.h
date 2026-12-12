#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/RHI/RHITypes.h"
#include "Fire2D/Scene/BehaviourManager.h"
#include "Fire2D/Scene/CameraManager.h"
#include "Fire2D/Scene/FixedBehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/LateBehaviourManager.h"
#include "Fire2D/Scene/LightManager.h"
#include "Fire2D/Scene/RenderSettings.h"
#include "Fire2D/Scene/RenderStats.h"
#include "Fire2D/Scene/RendererManager.h"
#include "Fire2D/Scene/VolumeManager.h"
#include "Fire2D/Scene/ShadowFrameData.h"

#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Fire2D {

class Application; // forward declaration
class ForwardLightGrid;
namespace UI { class SDFTextBatch; }
namespace Graphics { struct LightConstantsLayout; }
namespace Render { class RenderPipeline; class ShadowPass; } // ставят m_OnAfterOpaque / m_ShadowFrame (friend)

// Scene - полиморфная сущность. Наследуйся и переопредели OnLoad() чтобы
// наполнить сцену объектами. Application владеет активной сценой и сменяет её
// через Application::LoadScene(std::make_unique<MyScene>()).
//
// Пример:
//   class GameScene : public Fire2D::Scene {
//       void OnLoad() override {
//           auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
//           cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };  // фон экрана
//           cam->MakeMain();
//           Instantiate<Player>();
//       }
//   };
//
//   app->LoadScene(std::make_unique<GameScene>());
class FIRE2D_EXPORT Scene {
public:
    explicit Scene(uint32_t batchSize = 4096);
    virtual ~Scene();   // в .cpp: unique_ptr<SDFTextBatch> с неполным типом

    Scene(const Scene&)            = delete;
    Scene& operator=(const Scene&) = delete;

    // --- Lifecycle (переопределяй в наследниках) ----------------------------
    // OnLoad   - когда сцена становится активной в Application. Наполни её здесь.
    // OnUnload - перед выгрузкой (до Clear всех объектов).
    virtual void OnLoad()   {}
    virtual void OnUnload() {}

    // Цвет очистки фона - НЕ на сцене (Unity-parity). Экран чистится
    // MainCamera->backgroundColor (Camera.backgroundColor + clearFlags),
    // ровно как target-камеры. См. Graphics::BaseCamera::backgroundColor.

    // Освещение сцены (Unity RenderSettings): ambient для освещаемых
    // материалов. Источники света - компоненты Light.
    RenderSettings renderSettings;

    // --- Создание объектов --------------------------------------------------
    template<typename T = GameObject, typename... Args>
    T* Instantiate(Args&&... args) {
        return InstantiateImpl<T>(true, std::forward<Args>(args)...);
    }

    template<typename T = GameObject>
    T* InstantiateDeferred() {
        return InstantiateImpl<T>(false);
    }

    // --- Доступ к Application -----------------------------------------------
    Application* GetApplication() const { return m_App; }

    // --- Загрузка из файла (заглушка) ---------------------------------------
    // Пока возвращает пустую базовую сцену и логирует warning.
    // В будущем распарсит JSON/binary и построит объекты.
    static std::unique_ptr<Scene> LoadFromFile(const std::string& path);

    // --- Обновление и рендер (вызывается Application'ом) --------------------
    void FixedUpdate(float dt);
    void Update(float dt);
    void Render();
    // Optional per-view lighting for previews. Scene lights and settings stay untouched.
    void RenderWithLighting(const Graphics::LightConstantsLayout* lighting);

    // Сколько рендереров нарисовал / отсёк последний Render() (см. RenderStats).
    // Runtime override for diagnostics. Scene files keep automatic selection.
    LightingPath lightingPath = LightingPath::Automatic;
    const RenderStats& LastRenderStats() const { return m_LastRenderStats; }

    // Немедленно уничтожить все объекты (OnDestroy на каждом).
    void Clear();
    void FlushPendingObjects() { FlushPending(); }

    // --- Физика -------------------------------------------------------------
    PhysicsWorld&       GetPhysics()       { return m_Physics; }
    const PhysicsWorld& GetPhysics() const { return m_Physics; }

    // --- Менеджеры Unity-like dispatch'а ------------------------------------
    // Behaviour/Renderer Register'ятся в эти менеджеры на OnAttach (если
    // enabled) либо при SetEnabled(true). Hot loop ходит ТОЛЬКО по active-
    // листам - disabled-компоненты физически не видны.
    BehaviourManager&      BehaviourMgr()      { return m_BehaviourMgr; }
    FixedBehaviourManager& FixedBehaviourMgr() { return m_FixedBehaviourMgr; }
    LateBehaviourManager&  LateBehaviourMgr()  { return m_LateBehaviourMgr; }
    RendererManager&       RendererMgr()       { return m_RendererMgr; }
    CameraManager&         CameraMgr()         { return m_CameraMgr; }
    LightManager&          LightMgr()          { return m_LightMgr; }
    VolumeManager&         VolumeMgr()         { return m_VolumeMgr; }

    // --- Информация ---------------------------------------------------------
    std::size_t ObjectCount() const { return m_Objects.size(); }

    // true если на сцене есть живой SpriteRenderer с material->GrabsSceneColor()
    // - Application зовёт ДО Render(), чтобы решить: гнать ли сцену через
    // offscreen-RT и снимать ли scene-color grab (refraction). Лёгкий O(N) скан.
    bool NeedsSceneColorGrab() const;

    // Unity-style FindObjectsOfType: возвращает все объекты, dynamic_cast'имые
    // к T. Не включает m_Pending (только что Instantiate'd объекты появятся
    // на следующем FlushPending) и уничтоженные (Destroy) - их уже нет, хотя
    // память живёт до PurgeDestroyed.
    template<typename T>
    std::vector<T*> FindObjectsOfType() const {
        std::vector<T*> out;
        out.reserve(m_Objects.size());
        for (const auto& o : m_Objects) {
            if (!o->IsAlive()) continue;
            if (auto* p = dynamic_cast<T*>(o.get())) out.push_back(p);
        }
        return out;
    }

    // Unity-style FindObjectsOfType для КОМПОНЕНТОВ: возвращает компонент T с
    // каждого GameObject'а, у которого он есть (в отличие от FindObjectsOfType,
    // который кастит сами GameObject'ы). Нужен для типов вроде Camera/Light,
    // живущих как Component, а не как GameObject-наследник.
    // Уничтоженные объекты пропускаются (как в FindObjectsOfType).
    template<typename T>
    std::vector<T*> FindComponentsOfType() const {
        std::vector<T*> out;
        for (const auto& o : m_Objects) {
            if (!o->IsAlive()) continue;
            if (auto* c = o->GetComponent<T>()) out.push_back(c);
        }
        return out;
    }

    // Unity-style GetRootGameObjects: только верхнеуровневые объекты
    // (GetParent() == nullptr). Удобно для сериализации, иерархических обходов
    // и иногда быстрее FindObjectsOfType (нет dynamic_cast'а).
    // Уничтоженные объекты пропускаются.
    std::vector<GameObject*> GetRootGameObjects() const {
        std::vector<GameObject*> roots;
        roots.reserve(m_Objects.size());
        for (const auto& o : m_Objects) {
            if (o->IsAlive() && !o->GetParent()) roots.push_back(o.get());
        }
        return roots;
    }

private:
    friend class Application;
    friend class SceneSerializer;
    friend class Render::RenderPipeline;   // ставит m_OnAfterOpaque (grab-callback)
    friend class Render::ShadowPass;       // ставит m_ShadowFrame (тени кадра)

    template<typename T, typename... Args>
    T* InstantiateImpl(bool callInit, Args&&... args) {
        static_assert(std::is_base_of_v<GameObject, T>,
                      "T must derive from Fire2D::GameObject");
        auto obj     = std::make_shared<T>(std::forward<Args>(args)...);
        obj->m_Scene = this;
        if (callInit) obj->OnInit();
        m_Pending.push_back(obj);
        return obj.get();
    }

    void FlushPending();
    void PurgeDestroyed();
    // Unregister всех Behaviour/Renderer-компонентов destroy'нутого объекта
    // из менеджеров (+ фаер OnDisable). Вызывается из PurgeDestroyed ПЕРЕД
    // OnDestroy самого GameObject'а.
    void UnregisterComponentsFromManagers(GameObject* go);

    BehaviourManager      m_BehaviourMgr;
    FixedBehaviourManager m_FixedBehaviourMgr;
    LateBehaviourManager  m_LateBehaviourMgr;
    RendererManager       m_RendererMgr;
    RenderStats           m_LastRenderStats;
    std::unique_ptr<ForwardLightGrid> m_LightGrid;
    CameraManager         m_CameraMgr;
    LightManager          m_LightMgr;
    VolumeManager         m_VolumeMgr;

    // ВАЖНО: m_Physics объявлен ПЕРЕД m_Objects. Деструкторы C++ идут в обратном
    // порядке объявления, значит сначала уничтожатся объекты (и их колайдеры,
    // которые в ~Collider() вызовут PhysicsWorld::Unregister) и только потом
    // m_Physics. Иначе - use-after-free.
    PhysicsWorld          m_Physics;
    Graphics::SpriteBatch m_Batch;
    Graphics::LineBatch   m_SceneLineBatch; // мировые LineRenderer/ShapeRenderer (sorted-проход, ctx.Lines())
    // SDF-текст в мире (TextRenderer, ctx.Text()). Создаётся при первом
    // рендере с устройством (нужен шейдер SDF_Text).
    std::unique_ptr<UI::SDFTextBatch> m_SceneTextBatch;
    Graphics::LineBatch   m_LineBatch;      // Debug:: immediate overlay (флашится ПОСЛЕДНИМ, поверх всего)
    Application*          m_App = nullptr;

    std::vector<std::shared_ptr<GameObject>> m_Objects;
    std::vector<std::shared_ptr<GameObject>> m_Pending;

    // Grab-callback ставится Render::RenderPipeline каждый кадр (только когда
    // нужен scene-color grab И сцена идёт через RT); Scene::Render зовёт его на
    // границе opaque->transparent. Scene не знает про RT/Graphics-внутренности.
    std::function<void()> m_OnAfterOpaque;

    // Тени кадра (Render::ShadowPass, до камер) -> LightConstants в Render().
    ShadowFrameData m_ShadowFrame;
};

} // namespace Fire2D
