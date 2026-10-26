// ManagerTests - Unity-like manager-based dispatch (BehaviourManager,
// FixedBehaviourManager, LateBehaviourManager, RendererManager).
//
// Покрывает:
//   - Register на AddComponent / OnEnable fire на attach (если enabled).
//   - SetEnabled(false) - OnDisable + Unregister; disabled Behaviour не
//     получает Update/LateUpdate.
//   - SetEnabled(true) - re-register + OnEnable; компонент тикается на
//     СЛЕДУЮЩИЙ кадр (snapshot pattern).
//   - OnStart fires ровно один раз.
//   - Destroy - OnDisable + Unregister в PurgeDestroyed перед OnDestroy.
//   - Re-entrancy: A enables/disables B в OnUpdate.
//   - FixedUpdate REVERSED order (GameObject первый, Components/Behaviour'ы потом).
//   - Renderer: тот же contract через RendererManager.
//   - SetEnabled idempotent (same value = no callback).

#include "TestHarness.h"

#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/BehaviourManager.h>
#include <Fire2D/Scene/FixedBehaviourManager.h>
#include <Fire2D/Scene/LateBehaviourManager.h>
#include <Fire2D/Scene/Component.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/RendererManager.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Tilemap/Tilemap.h>
#include <Fire2D/Tilemap/TilemapRenderer.h>
#include <Fire2D/Tilemap/Tileset.h>

#include <memory>

#include <algorithm>
#include <vector>

using namespace Fire2D;

namespace {

// Тестовый Behaviour с per-callback счётчиками.
struct TestBehaviour : public Behaviour {
    int onEnableCount  = 0;
    int onDisableCount = 0;
    int startCount     = 0;
    int updateCount    = 0;
    int lateCount      = 0;
    int fixedCount     = 0;

    // Side-effect lambdas - для re-entrancy сценариев.
    std::function<void()> onUpdateExtra;

    void OnEnable()  override { ++onEnableCount; }
    void OnDisable() override { ++onDisableCount; }
    void OnStart()   override { ++startCount; }
    void OnUpdate(float) override {
        ++updateCount;
        if (onUpdateExtra) onUpdateExtra();
    }
    void OnLateUpdate(float)  override { ++lateCount; }
    void OnFixedUpdate(float) override { ++fixedCount; }
};

// GameObject который пишет последовательность fixed-вызовов в общий вектор.
struct OrderRecorderGO : public GameObject {
    std::vector<int>* sequence = nullptr;
    int               token    = 0;
    void OnFixedUpdate(float) override { if (sequence) sequence->push_back(token); }
};

struct OrderRecorderComp : public Behaviour {
    std::vector<int>* sequence = nullptr;
    int               token    = 0;
    void OnFixedUpdate(float) override { if (sequence) sequence->push_back(token); }
};

// Хелпер: содержит ли вектор данный указатель (учитывая lazy-null).
template<typename T>
bool ContainsPointer(const std::vector<T*>& v, T* p) {
    return std::find(v.begin(), v.end(), p) != v.end();
}

} // namespace

void RunManagerTests() {
    Test::Suite s("Managers");

    // 1. Register на AddComponent когда enabled (default) + OnEnable fired.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();
        CHECK(b->IsEnabled() == true);
        CHECK(b->onEnableCount == 1);    // initial OnEnable fired on attach
        CHECK(b->onDisableCount == 0);
        CHECK(ContainsPointer(scene.BehaviourMgr().Snapshot(), static_cast<Behaviour*>(b)));
        CHECK(ContainsPointer(scene.LateBehaviourMgr().Snapshot(), static_cast<Behaviour*>(b)));
        CHECK(ContainsPointer(scene.FixedBehaviourMgr().Snapshot(), static_cast<Behaviour*>(b)));
    }

    // 2. SetEnabled(false) unregisters + fires OnDisable; OnUpdate skipped.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();
        scene.Update(0.016f);
        CHECK(b->updateCount == 1);
        CHECK(b->startCount  == 1);

        b->SetEnabled(false);
        CHECK(b->onDisableCount == 1);
        scene.Update(0.016f);
        CHECK(b->updateCount == 1);          // ticks NOT incremented
        CHECK(b->lateCount   == 1);          // late tick count тоже не должен расти (после прошлого update'а был 1)

        // После Compact (внутри Tick) lazy-null уплотнён.
        CHECK(!ContainsPointer(scene.BehaviourMgr().Snapshot(), static_cast<Behaviour*>(b)));
        CHECK(!ContainsPointer(scene.LateBehaviourMgr().Snapshot(), static_cast<Behaviour*>(b)));
    }

    // 3. SetEnabled(true) re-registers + OnEnable; компонент тикается NEXT frame.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();

        // Старт с disabled (но компонент уже attached; OnAttach fired OnEnable
        // т.к. дефолт true). Сначала сбросим счётчики после OnAttach:
        b->SetEnabled(false);
        b->onEnableCount  = 0;
        b->onDisableCount = 0;
        b->updateCount    = 0;
        b->startCount     = 0;
        scene.Update(0.016f);                // disabled - не тикается
        CHECK(b->updateCount == 0);
        CHECK(b->startCount  == 0);

        b->SetEnabled(true);
        CHECK(b->onEnableCount == 1);
        // Re-registered в конец списка. snapshot ткущего цикла уже взят,
        // НО - мы НЕ внутри Tick'а: новые элементы попадут в СЛЕДУЮЩИЙ Update.
        // Test pattern: Register между Tick'ами - элемент сразу попадает в
        // next Update (нет snapshot_len ограничения - snapshot берётся в
        // начале Tick'а). Так что:
        scene.Update(0.016f);
        CHECK(b->startCount  == 1);
        CHECK(b->updateCount == 1);
    }

    // 4. OnStart fires ровно один раз.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();
        scene.Update(0.016f);
        scene.Update(0.016f);
        scene.Update(0.016f);
        CHECK(b->startCount == 1);
        CHECK(b->updateCount == 3);
    }

    // 5. Destroy unregisters + fires OnDisable + затем OnDestroy объекта.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();
        scene.Update(0.016f);
        CHECK(b->onDisableCount == 0);

        go->Destroy();
        scene.Update(0.016f);                // PurgeDestroyed внутри
        // b теперь dangling - не разыменовываем; но мы успели зафиксировать
        // onDisableCount ДО PurgeDestroyed невозможно. Вместо этого
        // проверим что менеджер пуст.
        CHECK(scene.BehaviourMgr().Size() == 0);
        CHECK(scene.LateBehaviourMgr().Size() == 0);
        CHECK(scene.FixedBehaviourMgr().Size() == 0);
    }

    // 5b. Destroy: проверка OnDisable fired - используем флаг в общей памяти
    //     (компонент уничтожен вместе с объектом, поэтому пишем в внешний
    //     счётчик через side-channel: lambda capturing внешний int).
    {
        Scene scene;
        int disableHits = 0;

        struct CountingBehaviour : public Behaviour {
            int* sink = nullptr;
            void OnDisable() override { if (sink) (*sink)++; }
        };

        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<CountingBehaviour>();
        b->sink = &disableHits;

        scene.Update(0.016f);
        CHECK(disableHits == 0);

        go->Destroy();
        scene.Update(0.016f);
        CHECK(disableHits == 1);
    }

    // 6. Re-entrancy: A disables B в OnUpdate; B (стоит ПОЗЖЕ в списке) skip'нут в текущем кадре.
    {
        Scene scene;
        auto* goA = scene.Instantiate<GameObject>();
        auto* a   = goA->AddComponent<TestBehaviour>();
        auto* goB = scene.Instantiate<GameObject>();
        auto* b   = goB->AddComponent<TestBehaviour>();

        // A goes ПЕРЕД B в менеджере (Register порядок). A в OnUpdate
        // выключит B - менеджер видит lazy-null когда дойдёт до B.
        a->onUpdateExtra = [b]{ b->SetEnabled(false); };

        scene.Update(0.016f);
        CHECK(a->updateCount == 1);
        CHECK(b->updateCount == 0);      // B disabled до тика B
        CHECK(b->onDisableCount == 1);   // OnDisable fired через SetEnabled(false)
    }

    // 7. Re-entrancy: A enables B в OnUpdate; B ticks NEXT frame, не в текущем.
    {
        Scene scene;
        auto* goA = scene.Instantiate<GameObject>();
        auto* a   = goA->AddComponent<TestBehaviour>();
        auto* goB = scene.Instantiate<GameObject>();
        auto* b   = goB->AddComponent<TestBehaviour>();

        // Сначала disable B (уже после attach: counters сбросим)
        b->SetEnabled(false);
        a->updateCount = 0;
        b->updateCount = 0;
        b->onEnableCount  = 0;
        b->onDisableCount = 0;

        // A in OnUpdate enables B - B попадает в конец m_Active.
        // snapshot_len уже взят БЕЗ B → B пропускает этот кадр.
        a->onUpdateExtra = [b]{ b->SetEnabled(true); };

        scene.Update(0.016f);
        CHECK(a->updateCount == 1);
        CHECK(b->onEnableCount == 1);    // OnEnable fired (synchronous)
        CHECK(b->updateCount == 0);      // но в этот кадр НЕ тикнул

        scene.Update(0.016f);
        CHECK(b->updateCount == 1);      // в следующий кадр - тикнул
    }

    // 8. FixedUpdate REVERSED order: GameObject FIRST, components SECOND.
    {
        Scene scene;
        std::vector<int> sequence;

        auto* go        = scene.Instantiate<OrderRecorderGO>();
        go->sequence    = &sequence;
        go->token       = 1;              // GameObject-script
        auto* comp      = go->AddComponent<OrderRecorderComp>();
        comp->sequence  = &sequence;
        comp->token     = 2;              // physics-like Behaviour-component

        scene.Update(0.016f);             // нужно чтобы comp получил OnStart
        sequence.clear();

        scene.FixedUpdate(0.02f);
        CHECK(sequence.size() == 2);
        CHECK(sequence[0] == 1);          // GameObject первый
        CHECK(sequence[1] == 2);          // Behaviour-component второй
    }

    // 9. Renderer registration через RendererManager.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* sr = go->AddComponent<SpriteRenderer>();
        CHECK(sr->IsEnabled() == true);
        CHECK(ContainsPointer(scene.RendererMgr().Active(), static_cast<Renderer*>(sr)));

        sr->SetEnabled(false);
        // После lazy-null - sr на месте, но nullptr. Compact() уберёт.
        scene.RendererMgr().Compact();
        CHECK(!ContainsPointer(scene.RendererMgr().Active(), static_cast<Renderer*>(sr)));

        sr->SetEnabled(true);
        CHECK(ContainsPointer(scene.RendererMgr().Active(), static_cast<Renderer*>(sr)));
    }

    // 10. SetEnabled idempotent (тот же value = no callback).
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* b  = go->AddComponent<TestBehaviour>();
        // После attach onEnableCount = 1; сбросим.
        b->onEnableCount  = 0;
        b->onDisableCount = 0;

        b->SetEnabled(true);              // already true
        CHECK(b->onEnableCount == 0);
        CHECK(b->onDisableCount == 0);

        b->SetEnabled(false);
        CHECK(b->onDisableCount == 1);
        b->SetEnabled(false);             // already false
        CHECK(b->onDisableCount == 1);
    }

    // 11. Scene::Clear очищает менеджеры (defensive).
    {
        Scene scene;
        scene.Instantiate<GameObject>()->AddComponent<TestBehaviour>();
        scene.Instantiate<GameObject>()->AddComponent<SpriteRenderer>();
        scene.Update(0.016f);
        CHECK(scene.BehaviourMgr().Size() > 0);
        CHECK(scene.RendererMgr().Size() > 0);

        scene.Clear();
        CHECK(scene.BehaviourMgr().Size() == 0);
        CHECK(scene.FixedBehaviourMgr().Size() == 0);
        CHECK(scene.LateBehaviourMgr().Size() == 0);
        CHECK(scene.RendererMgr().Size() == 0);
    }

    // 12. Renderer, добавленный самим GameObject'ом при Instantiate (как Tilemap
    //     добавляет TilemapRenderer), РЕГИСТРИРУЕТСЯ в RendererManager.
    //     Регрессия: Tilemap добавлял рендерер в КОНСТРУКТОРЕ, где
    //     GetScene()==nullptr → RegisterIntoManager молча пропускалась → тайлы
    //     не рисовались, хотя физика (TilemapCollider, добавляется ПОСЛЕ
    //     Instantiate) работала. Фикс: AddComponent перенесён в Tilemap::OnInit
    //     (как у ParticleSystem/Canvas). Renderer обязан быть в Active().
    {
        Scene scene;
        auto* map = scene.Instantiate<Tilemap>(std::make_shared<Tileset>());
        auto* tr  = map->GetComponent<TilemapRenderer>();
        CHECK(tr != nullptr);                                   // рендерер добавлен
        CHECK(ContainsPointer(scene.RendererMgr().Active(),
                              static_cast<Renderer*>(tr)));     // и ЗАРЕГИСТРИРОВАН
    }
}
