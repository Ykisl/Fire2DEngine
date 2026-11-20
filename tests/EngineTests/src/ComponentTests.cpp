// Компоненты объекта: несколько одного типа (порядок добавления), запрет второго
// экземпляра (DisallowMultipleComponent, вместе с наследниками; движковые
// Body2D / Camera), добавление из OnStart соседа во время обхода, обратный
// порядок уничтожения, две цепи SpringBone на одной кости. Pure-cpu.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>

#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

struct Tagged : Component {
    int tag = 0;
    int attach = 0;
    std::vector<int>* destroyed = nullptr;
    explicit Tagged(int t = 0) : tag(t) {}
    void OnAttach() override { ++attach; }
    ~Tagged() override { if (destroyed) destroyed->push_back(tag); }
};

struct OtherComp : Component {};

struct UniqueBase : Component {
    using DisallowMultipleComponent = UniqueBase;
};
struct UniqueChild : UniqueBase {};

// OnStart добавляет соседей - объект в этот момент обходится Scene::Update.
struct Spawner : Component {
    int spawned = 0;
    void OnStart() override {
        for (int i = 0; i < 8; ++i) gameObject->AddComponent<Tagged>(100 + i);
        spawned = 8;
    }
};
struct CountUpdates : Component {
    int updates = 0;
    void OnUpdate(float) override { ++updates; }
};

} // namespace

void RunComponentTests() {
    Test::Suite s("Components");
    const LogLevel prevLog = GetLogLevel();

    // ---------- Несколько компонентов одного типа ----------
    {
        GameObject go;
        auto* a = go.AddComponent<Tagged>(1);
        auto* o = go.AddComponent<OtherComp>();
        auto* b = go.AddComponent<Tagged>(2);
        CHECK(a && b && a != b);
        CHECK(a->attach == 1 && b->attach == 1);
        CHECK(go.GetComponent<Tagged>() == a);                   // первый по порядку
        const auto all = go.GetComponents<Tagged>();
        CHECK(all.size() == 2 && all[0] == a && all[1] == b);    // порядок добавления
        std::vector<Component*> order;
        go.ForEachComponent([&](Component& c) { order.push_back(&c); });
        CHECK(order.size() == 3 && order[0] == a && order[1] == o && order[2] == b);
    }

    // ---------- DisallowMultipleComponent: тип и наследники ----------
    {
        SetLogLevel(LogLevel::Off);
        GameObject go;
        auto* u = go.AddComponent<UniqueBase>();
        CHECK(u != nullptr);
        CHECK(go.AddComponent<UniqueBase>() == nullptr);         // второй - нет
        CHECK(go.AddComponent<UniqueChild>() == nullptr);        // наследник тоже
        CHECK(go.GetComponents<UniqueBase>().size() == 1);
        CHECK(go.AddComponent<OtherComp>() != nullptr);          // прочие - можно

        GameObject go2;
        CHECK(go2.AddComponent<UniqueChild>() != nullptr);
        CHECK(go2.AddComponent<UniqueBase>() == nullptr);        // база при наследнике - нет
        CHECK(go2.AddComponent<UniqueChild>() == nullptr);
        SetLogLevel(prevLog);
    }

    // ---------- Движковые: одно тело, одна камера ----------
    {
        SetLogLevel(LogLevel::Off);
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        CHECK(go->AddComponent<Rigidbody2D>() != nullptr);
        CHECK(go->AddComponent<Rigidbody2D>() == nullptr);
        CHECK(go->AddComponent<KinematicBody2D>() == nullptr);  // тоже Body2D
        CHECK(go->AddComponent<CircleCollider>(0.5f) != nullptr);
        CHECK(go->AddComponent<CircleCollider>(0.2f) != nullptr);   // коллайдеров - сколько угодно
        CHECK(go->GetComponents<Collider>().size() == 2);
        CHECK(go->AddComponent<Camera>(5.0f) != nullptr);
        CHECK(go->AddComponent<Camera>(5.0f) == nullptr);
        CHECK(go->GetComponents<Camera>().size() == 1);
        SetLogLevel(prevLog);
    }

    // ---------- Добавление соседей из OnStart во время обхода ----------
    {
        Scene scene;
        auto* go  = scene.Instantiate<GameObject>();
        auto* sp  = go->AddComponent<Spawner>();
        auto* cnt = go->AddComponent<CountUpdates>();
        scene.Update(0.016f);   // OnStart Spawner'а добавляет 8 компонентов посреди обхода
        CHECK(sp->spawned == 8);
        CHECK(go->GetComponents<Tagged>().size() == 8);
        CHECK(cnt->updates == 1);
        scene.Update(0.016f);
        CHECK(cnt->updates == 2);
    }

    // ---------- Уничтожение в обратном порядке добавления ----------
    {
        std::vector<int> destroyed;
        {
            GameObject go;
            for (int i = 1; i <= 3; ++i) go.AddComponent<Tagged>(i)->destroyed = &destroyed;
        }
        CHECK(destroyed == (std::vector<int>{ 3, 2, 1 }));
    }

    // ---------- Две SpringBone на одной кости (PhysBone на Hair.Root) ----------
    {
        // root -> (left -> leftTip), (right -> rightTip), marker: каждая цепь берёт
        // свою ветку через ignore, гравитация гнёт обе. marker (лист без endpoint)
        // оставляет root ветвлением для обеих - root не вращается, как Hair.Root.
        Scene scene;
        auto* root   = scene.Instantiate<GameObject>();
        auto* left   = scene.Instantiate<GameObject>();
        auto* lTip   = scene.Instantiate<GameObject>();
        auto* right  = scene.Instantiate<GameObject>();
        auto* rTip   = scene.Instantiate<GameObject>();
        auto* marker = scene.Instantiate<GameObject>();
        left->SetParent(root);  lTip->SetParent(left);
        right->SetParent(root); rTip->SetParent(right);
        marker->SetParent(root);
        left->transform.localPosition  = { -0.3f, 0.0f, 0.0f };
        lTip->transform.localPosition  = { -0.5f, 0.0f, 0.0f };
        right->transform.localPosition = {  0.3f, 0.0f, 0.0f };
        rTip->transform.localPosition  = {  0.5f, 0.0f, 0.0f };
        auto* a = root->AddComponent<SpringBone>();
        auto* b = root->AddComponent<SpringBone>();
        CHECK(a && b && a != b);
        for (SpringBone* sb : { a, b }) { sb->gravity = 1.0f; sb->pull = 0.0f; sb->stiffness = 0.0f; }
        a->ignore.push_back(right);
        b->ignore.push_back(left);
        b->gravity = 2.0f;
        for (int i = 0; i < 120; ++i) scene.Update(1.0f / 60.0f);
        CHECK_MSG(lTip->transform.position().y < -0.1f, "left branch swings (first SpringBone)");
        CHECK_MSG(rTip->transform.position().y < -0.1f, "right branch swings (second SpringBone)");
        CHECK_NEAR(Length(lTip->transform.position() - left->transform.position()), 0.5, 1e-3);
        CHECK_NEAR(Length(rTip->transform.position() - right->transform.position()), 0.5, 1e-3);
        CHECK(Length(marker->transform.position()) < 1e-6f);    // root не повёрнут
    }
}
