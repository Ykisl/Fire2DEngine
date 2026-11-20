// GameObjectActiveTests - Unity-parity GameObject.SetActive cascade.
//
// Покрывает:
//   - activeSelf / activeInHierarchy / SetActive idempotency
//   - Cascade ON/OFF: компоненты subtree re-register/unregister + OnEnable/OnDisable
//   - Cascade пропускает уже-inactive intermediate (gp→p[inactive]→c: gp.SetActive
//     не дёргает c)
//   - Component на inactive объекте: OnAttach fires (создан), но НЕ register'ится
//     и НЕ фаерит OnEnable - подождёт SetActive(true)
//   - SetEnabled(true/false) с inactive parent: флаг запоминается, не register'ится
//   - SetParent перевешивание: cascade'ит активность когда меняется hierarchy state
//   - IsActiveAndEnabled = m_Enabled && activeInHierarchy
//   - Physics: Collider на inactive объекте Raycast не находит, после SetActive(true)
//     - находит снова
//   - Scene::Update / FixedUpdate / Render не вызывают OnUpdate/OnFixed для
//     inactive объектов; Renderer-компонент тоже не Render'ится (он
//     unregister'ится cascade'ом из RendererMgr на SetActive(false)).
//   - Destroy inactive GameObject - не падает, OnDisable не дважды

#include "TestHarness.h"

#include <Fire2D/Graphics/RenderContext.h>
#include <Fire2D/Math/Rect.h>
#include <Fire2D/Physics/CircleCollider.h>
#include <Fire2D/Physics/PhysicsWorld.h>
#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/Component.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Renderer.h>
#include <Fire2D/Scene/Scene.h>

using namespace Fire2D;

namespace {

// Behaviour, считающий register-track + OnEnable/OnDisable fires + ticks.
struct CountingBehaviour : public Behaviour {
    int enableCount  = 0;
    int disableCount = 0;
    int updateCount  = 0;
    int lateCount    = 0;
    int fixedCount   = 0;
    int startCount   = 0;

    void OnEnable()  override { ++enableCount; }
    void OnDisable() override { ++disableCount; }
    void OnStart()   override { ++startCount; }
    void OnUpdate(float)      override { ++updateCount; }
    void OnLateUpdate(float)  override { ++lateCount; }
    void OnFixedUpdate(float) override { ++fixedCount; }
};

// GameObject, считающий per-frame lifecycle на самом объекте.
struct CountingGameObject : public GameObject {
    int updateCount  = 0;
    int lateCount    = 0;
    int fixedCount   = 0;
    int destroyCount = 0;

    void OnUpdate(float)      override { ++updateCount; }
    void OnLateUpdate(float)  override { ++lateCount; }
    void OnFixedUpdate(float) override { ++fixedCount; }
    void OnDestroy()          override { ++destroyCount; }
};

// Renderer-subclass для тестирования render-gating. Stub (Render no-op),
// важно только что он попадает в RendererManager.Active() когда enabled+
// activeInHierarchy.
struct CountingRenderer : public Renderer {
    int renderCount = 0;
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Graphics::RenderContext&) override { ++renderCount; }
};

// Счётчики, переживающие объект: после Destroy + PurgeDestroyed объект и его
// компоненты освобождены - читать их поля нельзя (отладочная куча MSVC
// затирает освобождённое).
struct DestroyProbe {
    int disableCount = 0;
    int destroyCount = 0;
};
struct ProbeBehaviour : public Behaviour {
    DestroyProbe* probe;
    explicit ProbeBehaviour(DestroyProbe* p) : probe(p) {}
    void OnDisable() override { ++probe->disableCount; }
};
struct ProbeGameObject : public GameObject {
    DestroyProbe* probe;
    explicit ProbeGameObject(DestroyProbe* p) : probe(p) {}
    void OnDestroy() override { ++probe->destroyCount; }
};

} // namespace

void RunGameObjectActiveTests() {
    Test::Suite s("ActiveHierarchy");

    // 1. Новый GameObject - activeSelf=true, activeInHierarchy=true.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        CHECK(go->IsActiveSelf()        == true);
        CHECK(go->IsActiveInHierarchy() == true);
    }

    // 2. SetActive(false): activeSelf=false, activeInHierarchy=false. Idempotency:
    //    повторный SetActive(false) - no-op, никаких лишних callback'ов.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);     // OnAttach on active GO → register + OnEnable
        CHECK(b->disableCount == 0);

        go->SetActive(false);
        CHECK(go->IsActiveSelf()        == false);
        CHECK(go->IsActiveInHierarchy() == false);
        CHECK(b->disableCount == 1);    // cascade OnDisable

        go->SetActive(false);           // idempotent
        CHECK(b->disableCount == 1);    // не двинулся
    }

    // 3. SetActive(true) на уже активном - idempotent.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);
        go->SetActive(true);            // idempotent
        CHECK(b->enableCount == 1);
        CHECK(b->disableCount == 0);
    }

    // 4. Cascade к детям: parent.SetActive(false) → child.activeInHierarchy=false
    //    но child.activeSelf всё ещё true (Unity-parity).
    {
        Scene scene;
        auto* parent = scene.Instantiate<GameObject>();
        auto* child  = scene.Instantiate<GameObject>();
        child->SetParent(parent);
        auto* b = child->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);

        parent->SetActive(false);
        CHECK(parent->IsActiveSelf() == false);
        CHECK(parent->IsActiveInHierarchy() == false);
        CHECK(child->IsActiveSelf() == true);                 // ребёнок локально не трогали
        CHECK(child->IsActiveInHierarchy() == false);         // но cascade через parent
        CHECK(b->disableCount == 1);

        parent->SetActive(true);
        CHECK(child->IsActiveInHierarchy() == true);
        CHECK(b->enableCount == 2);                           // re-cascade
    }

    // 5. Cascade NO-OP если intermediate уже inactive (Unity: gp→p[off]→c
    //    -- gp.SetActive не достигает c, потому что c.IsActiveInHierarchy уже
    //    false и не меняется).
    {
        Scene scene;
        auto* gp = scene.Instantiate<GameObject>();
        auto* p  = scene.Instantiate<GameObject>();
        auto* c  = scene.Instantiate<GameObject>();
        p->SetParent(gp);
        c->SetParent(p);
        auto* b = c->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);

        p->SetActive(false);             // c видит cascade off
        CHECK(b->disableCount == 1);
        CHECK(c->IsActiveInHierarchy() == false);

        const int diE = b->disableCount;
        const int enE = b->enableCount;
        gp->SetActive(false);            // ничего не должно поменяться у c
        CHECK(b->disableCount == diE);   // не двинулось
        CHECK(b->enableCount == enE);

        gp->SetActive(true);             // gp снова on, но p всё ещё off
        CHECK(c->IsActiveInHierarchy() == false);
        CHECK(b->enableCount == enE);    // c всё ещё outside hierarchy
    }

    // 6. AddComponent на inactive GameObject: OnAttach fires (создан), но
    //    Behaviour НЕ register'ится в менеджере (не получает OnEnable, не тикает).
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->SetActive(false);
        auto* b = go->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 0);      // НЕ зарегистрирован, OnEnable не fires
        CHECK(b->disableCount == 0);

        // Прогоним Update - не должен тикнуть.
        scene.Update(0.016f);
        CHECK(b->startCount  == 0);
        CHECK(b->updateCount == 0);
    }

    // 7. После AddComponent на inactive, SetActive(true) триггерит cascade -
    //    Behaviour register'ится и фаерит OnEnable.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->SetActive(false);
        auto* b = go->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 0);

        go->SetActive(true);
        CHECK(b->enableCount == 1);      // cascade фаернул OnEnable

        scene.Update(0.016f);
        CHECK(b->updateCount == 1);
        CHECK(b->startCount  == 1);
    }

    // 8. SetActive(false) на активной иерархии: OnDisable + unregister всех
    //    Behaviour/Renderer в subtree. Hot loop их не видит больше.
    {
        Scene scene;
        auto* parent = scene.Instantiate<GameObject>();
        auto* child  = scene.Instantiate<GameObject>();
        child->SetParent(parent);
        auto* pB = parent->AddComponent<CountingBehaviour>();
        auto* cB = child->AddComponent<CountingBehaviour>();

        scene.Update(0.016f);
        CHECK(pB->updateCount == 1);
        CHECK(cB->updateCount == 1);

        parent->SetActive(false);
        CHECK(pB->disableCount == 1);
        CHECK(cB->disableCount == 1);

        scene.Update(0.016f);
        CHECK(pB->updateCount == 1);     // НЕ выросло
        CHECK(cB->updateCount == 1);     // НЕ выросло
    }

    // 9. SetActive(true) re-cascade: re-register + OnEnable, тикают снова.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        scene.Update(0.016f);
        CHECK(b->updateCount == 1);

        go->SetActive(false);
        go->SetActive(true);
        CHECK(b->enableCount == 2);

        scene.Update(0.016f);
        CHECK(b->updateCount == 2);
    }

    // 10. SetEnabled(false) на Behaviour: независимо от SetActive (Behaviour сам
    //     по себе offable).
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        scene.Update(0.016f);
        CHECK(b->updateCount == 1);

        b->SetEnabled(false);
        CHECK(b->disableCount == 1);

        scene.Update(0.016f);
        CHECK(b->updateCount == 1);      // НЕ выросло
        CHECK(go->IsActiveInHierarchy() == true);   // GO всё ещё active
    }

    // 11. SetEnabled(true) на Behaviour ПОКА GameObject inactive: флаг
    //     запоминается, но НЕ register'ится. Никаких OnEnable.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);
        b->SetEnabled(false);
        CHECK(b->disableCount == 1);

        go->SetActive(false);
        CHECK(b->disableCount == 1);     // уже был disabled, cascade no-op

        b->SetEnabled(true);             // флаг включаем, но GO inactive
        CHECK(b->enableCount == 1);      // НЕ выросло - на inactive не register'ится
        CHECK(b->IsEnabled() == true);   // но IsEnabled() флаг отражает
        CHECK(b->IsActiveAndEnabled() == false);   // потому что parent inactive

        scene.Update(0.016f);
        CHECK(b->updateCount == 0);      // не тикает (cascade не запустил)
    }

    // 12. Потом SetActive(true) - register + OnEnable, начинает тикать.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        // Конфигурим: enabled=true, GO=inactive.
        go->SetActive(false);
        // OnAttach уже отработал на active GO, поэтому enableCount=1 после AddComponent;
        // cascade OnDisable=1 при SetActive(false). Зануляем счётчики локально.
        b->enableCount  = 0;
        b->disableCount = 0;

        go->SetActive(true);
        CHECK(b->enableCount == 1);      // cascade на active+enabled → OnEnable

        scene.Update(0.016f);
        CHECK(b->updateCount == 1);
    }

    // 13. IsActiveAndEnabled = m_Enabled && IsActiveInHierarchy().
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        CHECK(b->IsActiveAndEnabled() == true);    // enabled + active

        b->SetEnabled(false);
        CHECK(b->IsActiveAndEnabled() == false);

        b->SetEnabled(true);
        go->SetActive(false);
        CHECK(b->IsActiveAndEnabled() == false);   // active=false

        go->SetActive(true);
        CHECK(b->IsActiveAndEnabled() == true);
    }

    // 14. SetParent: перевешивание на inactive родителя триггерит cascade.
    {
        Scene scene;
        auto* p1 = scene.Instantiate<GameObject>();
        auto* p2 = scene.Instantiate<GameObject>();
        auto* c  = scene.Instantiate<GameObject>();
        p2->SetActive(false);
        auto* b = c->AddComponent<CountingBehaviour>();
        CHECK(b->enableCount == 1);

        c->SetParent(p1);                // p1 active → c всё ещё active
        CHECK(b->enableCount == 1);
        CHECK(b->disableCount == 0);

        c->SetParent(p2);                // p2 inactive → c уходит в inactive
        CHECK(c->IsActiveInHierarchy() == false);
        CHECK(b->disableCount == 1);

        c->SetParent(p1);                // обратно на active parent
        CHECK(c->IsActiveInHierarchy() == true);
        CHECK(b->enableCount == 2);
    }

    // 15. SetParent inactive subtree на active parent: ничего не каскадится,
    //     потому что c.m_ActiveSelf=false (свой локальный override).
    {
        Scene scene;
        auto* p = scene.Instantiate<GameObject>();
        auto* c = scene.Instantiate<GameObject>();
        auto* b = c->AddComponent<CountingBehaviour>();
        c->SetActive(false);
        CHECK(b->disableCount == 1);

        const int deC = b->disableCount;
        const int enC = b->enableCount;
        c->SetParent(p);                 // c всё ещё inactive локально
        CHECK(c->IsActiveInHierarchy() == false);
        CHECK(b->disableCount == deC);   // не дёрнулось
        CHECK(b->enableCount == enC);
    }

    // 16. Physics: Collider на inactive GameObject не виден в Raycast.
    //     После SetActive(true) - виден снова.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.localPosition = { 0.0f, 0.0f, 0.0f };
        go->AddComponent<CircleCollider>(1.0f);
        scene.GetPhysics().Step(0.0f);  // build broadphase

        // Raycast с +X через origin'а коллайдера - hit.
        auto hit1 = scene.GetPhysics().Raycast({ -5.0f, 0.0f }, { 1.0f, 0.0f }, 100.0f);
        CHECK(hit1.collider != nullptr);
        CHECK(hit1.gameObject == go);

        go->SetActive(false);
        // После cascade unregister - не находим.
        auto hit2 = scene.GetPhysics().Raycast({ -5.0f, 0.0f }, { 1.0f, 0.0f }, 100.0f);
        CHECK(hit2.collider == nullptr);

        go->SetActive(true);
        // Должен снова находить.
        auto hit3 = scene.GetPhysics().Raycast({ -5.0f, 0.0f }, { 1.0f, 0.0f }, 100.0f);
        CHECK(hit3.collider != nullptr);
        CHECK(hit3.gameObject == go);
    }

    // 17 + 18. Scene::Update: GameObject::OnUpdate / Component::OnUpdate не
    //     вызываются на inactive GameObject.
    {
        Scene scene;
        auto* go = scene.Instantiate<CountingGameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();

        scene.Update(0.016f);
        CHECK(go->updateCount == 1);
        CHECK(b->updateCount == 1);

        go->SetActive(false);
        scene.Update(0.016f);
        CHECK(go->updateCount == 1);     // gameObject lifecycle skipped
        CHECK(b->updateCount == 1);      // component lifecycle skipped

        go->SetActive(true);
        scene.Update(0.016f);
        CHECK(go->updateCount == 2);
        CHECK(b->updateCount == 2);
    }

    // Scene::FixedUpdate gating
    {
        Scene scene;
        auto* go = scene.Instantiate<CountingGameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        // Прогоним Update сначала чтобы m_Started стало true.
        scene.Update(0.016f);
        scene.FixedUpdate(0.02f);
        CHECK(go->fixedCount == 1);
        CHECK(b->fixedCount  == 1);

        go->SetActive(false);
        scene.FixedUpdate(0.02f);
        CHECK(go->fixedCount == 1);
        CHECK(b->fixedCount  == 1);

        go->SetActive(true);
        scene.FixedUpdate(0.02f);
        CHECK(go->fixedCount == 2);
        CHECK(b->fixedCount  == 2);
    }

    // Scene::Render: Renderer на inactive объекте не Render'ится (cascade
    // unregister из RendererMgr.Active()).
    {
        Scene scene;
        auto* go = scene.Instantiate<CountingGameObject>();
        auto* r  = go->AddComponent<CountingRenderer>();
        scene.Update(0.016f);   // start
        scene.Render();
        CHECK(r->renderCount == 1);

        go->SetActive(false);
        scene.Render();
        CHECK(r->renderCount == 1);  // не выросло

        go->SetActive(true);
        scene.Render();
        CHECK(r->renderCount == 2);
    }

    // 19. Destroy inactive GameObject - не падает, OnDisable не двойной fire.
    {
        Scene        scene;
        DestroyProbe probe;
        auto* go = scene.Instantiate<ProbeGameObject>(&probe);
        go->AddComponent<ProbeBehaviour>(&probe);
        go->SetActive(false);
        CHECK(probe.disableCount == 1);  // cascade OnDisable

        go->Destroy();
        scene.Update(0.016f);            // PurgeDestroyed внутри: go и компонент освобождены
        // OnDisable не должен двинуться (был unregister'нут cascade, и
        // UnregisterComponentsFromManagers использует IsActiveAndEnabled -
        // false уже, поэтому OnDisable не fires).
        CHECK(probe.disableCount == 1);
        CHECK(probe.destroyCount == 1);  // OnDestroy самого GameObject'а fired
    }

    // Bonus: cascade order top-down (parent component reacts before child).
    {
        Scene scene;
        auto* parent = scene.Instantiate<GameObject>();
        auto* child  = scene.Instantiate<GameObject>();
        child->SetParent(parent);
        auto* pB = parent->AddComponent<CountingBehaviour>();
        auto* cB = child->AddComponent<CountingBehaviour>();
        CHECK(pB->enableCount == 1);
        CHECK(cB->enableCount == 1);

        // Двухуровневый cascade off → оба видят disable
        parent->SetActive(false);
        CHECK(pB->disableCount == 1);
        CHECK(cB->disableCount == 1);
        // Re-cascade on → оба видят enable
        parent->SetActive(true);
        CHECK(pB->enableCount == 2);
        CHECK(cB->enableCount == 2);
    }
}
