// Защита от уничтоженных объектов: флаг жизни GameObject / Component переживает объект.
//   - WeakRef<T>: пустая сразу после Destroy(), после освобождения памяти, после
//     удаления объекта без Destroy (Scene::Clear, деструктор); ссылка, взятая после
//     Destroy(), сразу пустая; Derived -> Base, сравнения, неполный тип в поле;
//   - Action: метод уничтоженного объекта не вызывается (и до, и после освобождения),
//     Count / bool его не считают, мёртвая запись не совпадает с подпиской нового
//     объекта на том же адресе;
//   - твины и последовательности: уничтоженный владелец - kill, значение не трогается;
//   - EventSystem / Navigation: выбранный объект и явный сосед после удаления - пусто;
//   - SpringBone: уничтоженный коллайдер и звено цепи не участвуют; PlanarReflection -
//     камера-двойник, уничтоженная отдельно, просто пропадает.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Animation/SequenceHandle.h>
#include <Fire2D/Animation/Tween.h>
#include <Fire2D/Animation/TweenHandle.h>
#include <Fire2D/Animation/TweenManager.h>
#include <Fire2D/Core/Action.h>
#include <Fire2D/Core/WeakRef.h>
#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/PlanarReflection.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/SpringBone.h>
#include <Fire2D/Scene/SpringBoneCollider.h>
#include <Fire2D/UI/Button.h>
#include <Fire2D/UI/EventSystem.h>

#include <memory>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Animation;

namespace {

constexpr float kDt = 0.016f;

struct Later;   // поле WeakRef с неполным типом
struct Holder { WeakRef<Later> ref; };
struct Later : GameObject {};

struct Enemy : GameObject {
    int hp = 10;
    void Hit(int d) { hp -= d; }
};

struct Health : Behaviour {
    int  damage = 0;
    void OnDamage(int d) { damage += d; }
};

} // namespace

void RunLifetimeTests() {
    Test::Suite suite("Lifetime");

    // ---------- WeakRef ----------
    {
        Scene scene;
        auto* enemy = scene.Instantiate<Enemy>();
        auto* health = enemy->AddComponent<Health>();
        scene.Update(kDt);

        WeakRef<Enemy>      e = enemy;
        WeakRef<GameObject> asBase = e;              // Derived -> Base
        WeakRef<Health>     h = health;
        CHECK(e && e.Get() == enemy && e == enemy && asBase == enemy);
        CHECK(h.Get() == health && h != nullptr);
        e->Hit(3);
        CHECK(enemy->hp == 7);

        enemy->Destroy();
        CHECK_MSG(!e && e == nullptr && e.Get() == nullptr, "empty right after Destroy()");
        CHECK_MSG(!asBase, "every reference to the object is empty");
        CHECK_MSG(!h, "a component's reference is empty with its object");
        WeakRef<Health> late = health;
        CHECK_MSG(!late, "a reference taken after Destroy() is empty at once");

        scene.Update(kDt);   // PurgeDestroyed: память освобождена
        CHECK_MSG(!e && !h && !late, "still empty after the memory is freed");

        auto* other = scene.Instantiate<Enemy>();
        WeakRef<Enemy> o = other;
        scene.Clear();       // без Destroy
        CHECK_MSG(!o, "empty after Scene::Clear (destroyed without Destroy)");

        WeakRef<Enemy> none;
        CHECK(!none && none == nullptr && none == WeakRef<Enemy>(nullptr));
    }
    {
        Holder holder;
        WeakRef<Later> outside;
        {
            Later standalone;   // вне сцены
            holder.ref = &standalone;
            outside    = &standalone;
            CHECK(holder.ref && outside == &standalone);
        }
        CHECK_MSG(!holder.ref && !outside, "an object outside a scene: empty after its destructor");
    }

    // ---------- Action: методы уничтоженных объектов ----------
    {
        Scene scene;
        Action<int> onDamage;
        auto* a = scene.Instantiate<Enemy>();
        auto* b = scene.Instantiate<Enemy>();
        auto* health = b->AddComponent<Health>();
        scene.Update(kDt);
        onDamage += { a, &Enemy::Hit };
        onDamage += { health, &Health::OnDamage };   // никто не отписывается
        onDamage(2);
        CHECK(a->hp == 8 && health->damage == 2 && onDamage.Count() == 2);

        b->Destroy();
        onDamage(2);
        CHECK_MSG(health->damage == 2, "a component of a destroyed object is not called (same frame)");
        CHECK(a->hp == 6 && onDamage.Count() == 1 && onDamage);

        a->Destroy();
        CHECK_MSG(!onDamage && onDamage.Count() == 0 && onDamage == nullptr,
                  "only destroyed objects left - the delegate counts as empty");
        scene.Update(kDt);   // память освобождена, отписки не было
        onDamage(5);         // не падает: флаги живут дольше объектов
        CHECK(!onDamage);

        // Новый объект может занять тот же адрес - мёртвая запись с ним не совпадает.
        auto* c = scene.Instantiate<Enemy>();
        onDamage += { c, &Enemy::Hit };
        CHECK(onDamage.Count() == 1);
        onDamage(1);
        CHECK(c->hp == 9);
        onDamage -= { c, &Enemy::Hit };
        CHECK_MSG(!onDamage, "-= removes the live subscription, not a dead record");
    }

    // ---------- Твины и последовательности ----------
    {
        auto& tm = TweenManager::Instance();
        tm.KillAll();
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        scene.Update(kDt);

        float v = 0.0f;
        bool  killed = false;
        Tween::ValueTo(v, 10.0f, 1.0f).SetOwner(go).OnKill([&] { killed = true; });
        tm.Tick(0.1f);
        CHECK(v > 0.0f && !killed);
        go->Destroy();
        scene.Update(kDt);   // владелец освобождён
        const float before = v;
        tm.Tick(0.1f);
        CHECK_MSG(killed && v == before, "a tween of a freed owner is killed, the value untouched");

        auto* target = scene.Instantiate<GameObject>();
        scene.Update(kDt);
        float a = 0.0f, b = 0.0f;
        bool  sequenceKilled = false;
        Sequence()
            .Append(Tween::ValueTo(a, 1.0f, 1.0f).SetOwner(target))
            .Append(Tween::ValueTo(b, 1.0f, 1.0f))
            .SetLoops(-1, TweenLoopType::Restart)
            .OnKill([&] { sequenceKilled = true; });
        tm.Tick(0.5f);
        CHECK(a > 0.0f && !sequenceKilled);
        target->Destroy();
        scene.Update(kDt);
        const float aBefore = a;
        tm.Tick(0.5f);
        tm.Tick(1.0f);
        CHECK_MSG(sequenceKilled && a == aBefore && b == 0.0f,
                  "a sequence with a tween of a destroyed object is killed (DOTween)");
        tm.KillAll();
    }

    // ---------- EventSystem / Navigation ----------
    {
        EventSystem es;
        auto first  = std::make_unique<GameObject>();
        auto second = std::make_unique<GameObject>();
        auto* top    = first->AddComponent<Button>();
        auto* bottom = second->AddComponent<Button>();
        top->navigation.mode = Navigation::Mode::Explicit;
        top->navigation.selectOnDown = bottom;
        CHECK(top->FindSelectableOnDown() == bottom);

        es.SetSelected(second.get());
        es.firstSelected = second.get();
        CHECK(es.Selected() == second.get() && es.firstSelected == second.get());
        second.reset();      // удалён между кадрами
        CHECK_MSG(es.Selected() == nullptr && !es.firstSelected,
                  "EventSystem: the selected object is gone - nothing selected");
        CHECK_MSG(top->FindSelectableOnDown() == nullptr, "Explicit neighbour is gone - no target");
        es.SetSelected(first.get());   // снятие выделения со старого не трогает освобождённое
        CHECK(es.Selected() == first.get() && top->IsSelected());
        es.SetSelected(nullptr);
    }

    // ---------- SpringBone: коллайдер и звено цепи ----------
    {
        Scene scene;
        auto* root = scene.Instantiate<GameObject>();
        auto* mid  = scene.Instantiate<GameObject>();
        auto* tip  = scene.Instantiate<GameObject>();
        mid->SetParent(root);
        tip->SetParent(mid);
        mid->transform.localPosition = { 0.5f, 0.0f, 0.0f };
        tip->transform.localPosition = { 0.5f, 0.0f, 0.0f };
        auto* spring = root->AddComponent<SpringBone>();
        spring->gravity = 1.0f;
        auto* ball = scene.Instantiate<GameObject>();
        ball->transform.localPosition = { 0.75f, -0.35f, 0.0f };
        auto* collider = ball->AddComponent<SpringBoneCollider>();
        collider->radius = 0.25f;
        spring->colliders.push_back(collider);
        for (int i = 0; i < 10; ++i) scene.Update(kDt);
        CHECK(spring->colliders[0].Get() == collider);

        ball->Destroy();
        for (int i = 0; i < 10; ++i) scene.Update(kDt);   // коллайдер освобождён, цепь качается дальше
        CHECK_MSG(!spring->colliders[0], "a destroyed collider leaves the list empty-handed");

        mid->Destroy();                                    // звено цепи - вместе с кончиком
        for (int i = 0; i < 10; ++i) scene.Update(kDt);
        CHECK_MSG(root->IsAlive() && root->GetChildren().empty(),
                  "the chain root keeps simulating without its destroyed joints");
    }

    // ---------- PlanarReflection: камера-двойник ----------
    {
        Scene scene;
        auto* mirror = scene.Instantiate<GameObject>();
        auto* refl   = mirror->AddComponent<PlanarReflection>();
        scene.Update(kDt);                                 // OnStart: дочерний объект с камерой
        Camera* twin = refl->ReflectionCamera();
        CHECK(twin && twin->gameObject->GetParent() == mirror);
        if (twin) twin->gameObject->Destroy();
        CHECK_MSG(refl->ReflectionCamera() == nullptr, "the twin camera destroyed on its own - null");
        scene.Update(kDt);                                 // освобождена
        scene.Update(kDt);                                 // OnLateUpdate без камеры
        CHECK(mirror->IsAlive() && refl->ReflectionCamera() == nullptr);
    }
}
