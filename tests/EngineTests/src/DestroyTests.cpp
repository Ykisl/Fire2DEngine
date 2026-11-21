// Отложенный Destroy: память живёт до конца Scene::Update, но для остальной сцены
// объекта уже нет - GetComponent / GetComponents / GetChildren и поиск по сцене его
// не отдают, его Behaviour'ы не тикают; в собственном удалении (OnDisable /
// OnDestroy) он свои компоненты видит; transform валиден до конца кадра.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/Component.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>

#include <algorithm>
#include <vector>

using namespace Fire2D;

namespace {

struct Tag : Component {};

// Счётчики - снаружи компонента: он освобождается в PurgeDestroyed.
struct Counts {
    int  updates = 0, lateUpdates = 0, fixedUpdates = 0, disables = 0;
    bool sawTagOnDisable = false;
};

struct Counter : Behaviour {
    Counts* counts = nullptr;
    void OnUpdate(float) override      { ++counts->updates; }
    void OnLateUpdate(float) override  { ++counts->lateUpdates; }
    void OnFixedUpdate(float) override { ++counts->fixedUpdates; }
    void OnDisable() override {
        ++counts->disables;
        counts->sawTagOnDisable = gameObject->GetComponent<Tag>() != nullptr;
    }
};

// Уничтожает чужой объект из своего OnUpdate (тикает раньше жертвы).
struct Killer : Behaviour {
    GameObject* victim = nullptr;
    void OnUpdate(float) override {
        if (victim) { victim->Destroy(); victim = nullptr; }
    }
};

struct Probe : GameObject {
    bool* sawTag = nullptr;
    void OnDestroy() override { *sawTag = GetComponent<Tag>() != nullptr; }
};

bool Contains(const std::vector<GameObject*>& v, const GameObject* o) {
    return std::find(v.begin(), v.end(), o) != v.end();
}

} // namespace

void RunDestroyTests() {
    Test::Suite suite("Destroy");

    // ---------- Дети, компоненты, поиск по сцене ----------
    {
        Scene scene;
        auto* parent = scene.Instantiate<GameObject>();
        auto* a = scene.Instantiate<GameObject>();
        auto* b = scene.Instantiate<GameObject>();
        a->SetParent(parent);
        b->SetParent(parent);
        a->AddComponent<Tag>();
        b->AddComponent<Tag>();
        parent->transform.localPosition = { 10.0f, 0.0f, 0.0f };
        a->transform.localPosition      = { 1.0f, 0.0f, 0.0f };
        scene.Update(0.016f);

        a->Destroy();
        CHECK(!a->IsAlive());
        CHECK_MSG(parent->GetChildren().size() == 1 && !Contains(parent->GetChildren(), a),
                  "a destroyed child leaves its parent's children at once");
        CHECK_MSG(a->GetComponent<Tag>() == nullptr && a->GetComponents<Tag>().empty(),
                  "GetComponent / GetComponents of a destroyed object are empty");
        CHECK_MSG(a->GetParent() == parent, "the destroyed object still knows its parent (transform)");
        CHECK_NEAR(a->transform.position().x, 11.0f, 1e-5f);
        CHECK_MSG(scene.FindComponentsOfType<Tag>().size() == 1, "FindComponentsOfType skips it");
        CHECK_MSG(scene.FindObjectsOfType<GameObject>().size() == 2, "FindObjectsOfType skips it");
        CHECK(b->GetComponent<Tag>() != nullptr);

        scene.Update(0.016f);   // PurgeDestroyed
        CHECK(scene.ObjectCount() == 2);
        CHECK(parent->GetChildren().size() == 1 && parent->GetChildren()[0] == b);

        // Каскад: родитель уходит со всеми детьми.
        parent->Destroy();
        CHECK(!b->IsAlive());
        CHECK_MSG(parent->GetChildren().empty(), "a destroyed object has no children");
        CHECK_MSG(scene.GetRootGameObjects().empty(), "GetRootGameObjects skips it");
        CHECK(scene.FindComponentsOfType<Tag>().empty());
        scene.Update(0.016f);
        CHECK(scene.ObjectCount() == 0);
    }

    // ---------- SetParent ----------
    {
        Scene scene;
        auto* dead  = scene.Instantiate<GameObject>();
        auto* alive = scene.Instantiate<GameObject>();
        auto* child = scene.Instantiate<GameObject>();
        auto* loner = scene.Instantiate<GameObject>();
        scene.Update(0.016f);

        dead->Destroy();
        child->SetParent(dead);
        CHECK_MSG(!child->IsAlive(), "parented under a destroyed object - destroyed with it (Unity)");

        loner->Destroy();
        loner->SetParent(alive);
        CHECK_MSG(alive->GetChildren().empty(), "a destroyed object does not join new parent's children");
        scene.Update(0.016f);
        CHECK(scene.ObjectCount() == 1 && alive->GetChildren().empty());
    }

    // ---------- Behaviour'ы уничтоженного объекта не тикают ----------
    {
        Scene scene;
        auto* killer   = scene.Instantiate<GameObject>()->AddComponent<Killer>();
        auto* victimGo = scene.Instantiate<GameObject>();
        Counts counts;
        victimGo->AddComponent<Counter>()->counts = &counts;
        scene.Update(0.016f);   // OnStart + первый тик
        CHECK(counts.updates == 1 && counts.lateUpdates == 1);

        killer->victim = victimGo;   // в следующем Update - раньше жертвы
        scene.FixedUpdate(0.02f);
        CHECK(counts.fixedUpdates == 1);
        scene.Update(0.016f);
        CHECK_MSG(counts.updates == 1, "no OnUpdate after Destroy() earlier in the frame");
        CHECK_MSG(counts.lateUpdates == 1, "no OnLateUpdate after Destroy()");
        CHECK(counts.disables == 1);
        CHECK(scene.ObjectCount() == 1);
    }
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        Counts counts;
        go->AddComponent<Counter>()->counts = &counts;
        scene.Update(0.016f);
        go->Destroy();
        scene.FixedUpdate(0.02f);
        CHECK_MSG(counts.fixedUpdates == 0, "no OnFixedUpdate after Destroy()");
        CHECK_MSG(counts.disables == 0, "OnDisable waits for the purge");
        scene.Update(0.016f);
        CHECK(counts.disables == 1);
    }

    // ---------- Собственное удаление видит свои компоненты ----------
    {
        Scene scene;
        bool   sawTagOnDestroy = false;
        Counts counts;
        auto* go = scene.Instantiate<Probe>();
        go->sawTag = &sawTagOnDestroy;
        go->AddComponent<Tag>();
        go->AddComponent<Counter>()->counts = &counts;
        scene.Update(0.016f);

        go->Destroy();
        CHECK(go->GetComponent<Tag>() == nullptr);
        scene.Update(0.016f);
        CHECK_MSG(counts.disables == 1 && counts.sawTagOnDisable, "OnDisable sees the object's own components");
        CHECK_MSG(sawTagOnDestroy, "OnDestroy sees the object's own components");
    }

    // ---------- OnDisable ребёнку, если родитель выключен после его Destroy ----------
    {
        Scene scene;
        auto* parent = scene.Instantiate<GameObject>();
        auto* child  = scene.Instantiate<GameObject>();
        child->SetParent(parent);
        Counts counts;
        child->AddComponent<Counter>()->counts = &counts;
        scene.Update(0.016f);

        child->Destroy();
        parent->SetActive(false);   // каскад до уничтоженного ребёнка не доходит
        CHECK(counts.disables == 0);
        scene.Update(0.016f);
        CHECK_MSG(counts.disables == 1, "the destroyed child still gets exactly one OnDisable");
        CHECK(scene.ObjectCount() == 1);
    }
}
