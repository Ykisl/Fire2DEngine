// BehaviourTests - Unity-parity Component-level `enabled` flag через Behaviour
// базу + IEnabled mixin-interface. Покрывает контракт IsEnabled() + skip
// lifecycle для disabled Behaviour, а также то что чистый Component (без
// IEnabled) не имеет IsEnabled и трактуется как всегда активный.

#include "TestHarness.h"

#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/Component.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/IEnabled.h>
#include <Fire2D/Scene/Scene.h>

using namespace Fire2D;

namespace {

struct LifecycleProbe : Behaviour {
    int starts = 0, pauses = 0, resumes = 0, focus = 0, warnings = 0;
    LifecycleProbe* disable = nullptr;
    LifecycleProbe* added = nullptr;
    void OnStart() override { ++starts; }
    void OnApplicationPause(bool paused) override {
        if (paused) ++pauses;
        else ++resumes;
    }
    void OnApplicationFocus(bool focused) override { focus += focused ? 1 : -1; }
    void OnLowMemory() override {
        ++warnings;
        if (disable && !added) {
            disable->SetEnabled(false);
            added = gameObject->AddComponent<LifecycleProbe>();
        }
    }
};

// Чистый Component - всегда enabled, считает per-frame вызовы.
struct PlainTicker : public Component {
    int updates = 0, lateUpdates = 0, fixedUpdates = 0, starts = 0;
    void OnStart()              override { ++starts; }
    void OnUpdate(float)        override { ++updates; }
    void OnLateUpdate(float)    override { ++lateUpdates; }
    void OnFixedUpdate(float)   override { ++fixedUpdates; }
};

// Behaviour - toggle'имый. Тот же счётчик.
struct ToggleTicker : public Behaviour {
    int updates = 0, lateUpdates = 0, fixedUpdates = 0, starts = 0;
    void OnStart()              override { ++starts; }
    void OnUpdate(float)        override { ++updates; }
    void OnLateUpdate(float)    override { ++lateUpdates; }
    void OnFixedUpdate(float)   override { ++fixedUpdates; }
};

// Body-like Behaviour с RenderPositionOverride: проверяем что override НЕ
// фаерится когда disabled (например, отключённый KinematicBody2D не должен
// влиять на рендер-позицию).
struct OverrideBody : public Behaviour {
    Math::Vec2 fakePos{ 99.0f, 99.0f };
    bool RenderPositionOverride(float, Math::Vec2& out) const override {
        out = fakePos; return true;
    }
};

} // namespace

void RunBehaviourTests() {
    Test::Suite s("Behaviour");

    {
        Test::Suite events("Application lifecycle");
        Scene scene;
        auto* active = scene.Instantiate<GameObject>()->AddComponent<LifecycleProbe>();
        auto* disabled = scene.Instantiate<GameObject>()->AddComponent<LifecycleProbe>();
        auto* inactive = scene.Instantiate<GameObject>()->AddComponent<LifecycleProbe>();
        auto* dead = scene.Instantiate<GameObject>()->AddComponent<LifecycleProbe>();
        inactive->gameObject->SetActive(false);
        dead->gameObject->Destroy();
        active->disable = disabled;
        detail::ApplicationLifecycle state;
        auto send = [&](ApplicationEvent e) {
            if (state.Accept(e)) scene.BehaviourMgr().NotifyApplicationEvent(e);
        };
        send(ApplicationEvent::Resume);
        send(ApplicationEvent::FocusGained);
        send(ApplicationEvent::FocusGained);
        CHECK(state.focused && !state.paused && active->focus == 1);
        send(ApplicationEvent::FocusLost);
        CHECK(!state.focused && !state.paused && active->focus == 0);
        send(ApplicationEvent::Pause);
        send(ApplicationEvent::Pause);
        CHECK(state.paused && active->pauses == 1 && active->resumes == 0);
        send(ApplicationEvent::LowMemory);
        CHECK(active->added && active->added->warnings == 0);
        send(ApplicationEvent::LowMemory);
        CHECK(active->warnings == 2 && active->added && active->added->warnings == 1);
        CHECK(disabled->warnings == 0 && inactive->warnings == 0 && dead->warnings == 0);
        send(ApplicationEvent::Resume);
        send(ApplicationEvent::Resume);
        CHECK(!state.paused && active->resumes == 1 && active->starts == 0);
        CHECK(disabled->resumes == 0 && inactive->resumes == 0 && dead->resumes == 0);
    }

    // IEnabled-interface контракт: чистый Component НЕ имеет IEnabled (cast == nullptr,
    // трактуется как всегда активный). Behaviour реализует IEnabled, возвращает
    // значение enabled-поля.
    {
        PlainTicker p;
        ToggleTicker t;
        CHECK(dynamic_cast<IEnabled*>(static_cast<Component*>(&p)) == nullptr);
        auto* te = dynamic_cast<IEnabled*>(static_cast<Component*>(&t));
        CHECK(te != nullptr);
        CHECK(te->IsEnabled() == true);  // Behaviour default enabled
        t.SetEnabled(false);
        CHECK(te->IsEnabled() == false);
        t.SetEnabled(true);
        CHECK(te->IsEnabled() == true);
    }

    // Disabled Behaviour не получает OnStart / OnUpdate / OnLateUpdate.
    {
        Scene scene;
        auto* go  = scene.Instantiate<GameObject>();
        auto* off = go->AddComponent<ToggleTicker>();
        off->SetEnabled(false);
        // Один frame.
        scene.Update(0.016f);
        CHECK(off->starts      == 0);
        CHECK(off->updates     == 0);
        CHECK(off->lateUpdates == 0);
    }

    // Enabled Behaviour ведёт себя как обычный Component.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* on = go->AddComponent<ToggleTicker>();
        scene.Update(0.016f);
        CHECK(on->starts      == 1);
        CHECK(on->updates     == 1);
        CHECK(on->lateUpdates == 1);
    }

    // Чистый Component тикает независимо от Behaviour-логики (IsEnabled() always true).
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* p  = go->AddComponent<PlainTicker>();
        scene.Update(0.016f);
        CHECK(p->starts      == 1);
        CHECK(p->updates     == 1);
        CHECK(p->lateUpdates == 1);
    }

    // Toggle во время игры: enable=false -> Update пропускается, потом enable=true
    // -> OnStart fires впервые, потом OnUpdate каждый кадр.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* t  = go->AddComponent<ToggleTicker>();
        t->SetEnabled(false);
        scene.Update(0.016f);                        // skip
        scene.Update(0.016f);                        // skip
        CHECK(t->starts == 0 && t->updates == 0);
        t->SetEnabled(true);
        scene.Update(0.016f);
        CHECK(t->starts == 1);                       // OnStart впервые сработал
        CHECK(t->updates == 1);
        scene.Update(0.016f);
        CHECK(t->starts == 1);                       // OnStart только один раз
        CHECK(t->updates == 2);
    }

    // OnFixedUpdate так же gated.
    {
        Scene scene;
        auto* go  = scene.Instantiate<GameObject>();
        auto* off = go->AddComponent<ToggleTicker>();
        // Component должен быть Started перед FixedUpdate. Прогоняем Update сперва
        // с enabled=true, затем выключаем и проверяем что FixedUpdate skip'ает.
        scene.Update(0.016f);
        CHECK(off->fixedUpdates == 0);
        scene.FixedUpdate(0.02f);
        CHECK(off->fixedUpdates == 1);               // enabled - fixed-update тикнул
        off->SetEnabled(false);
        scene.FixedUpdate(0.02f);
        CHECK(off->fixedUpdates == 1);               // disabled - skipped
        off->SetEnabled(true);
        scene.FixedUpdate(0.02f);
        CHECK(off->fixedUpdates == 2);               // снова enabled
    }

    // RenderPositionOverride пропускается у disabled Behaviour: GameObject::
    // RenderPosition должен вернуть transform.position() как будто override'а нет.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.localPosition = { 1.0f, 2.0f, 3.0f };
        auto* body = go->AddComponent<OverrideBody>();
        body->SetEnabled(true);
        auto wp = go->RenderPosition(0.5f);
        CHECK_NEAR(wp.x, 99.0, 1e-5);                // override активен
        CHECK_NEAR(wp.y, 99.0, 1e-5);
        CHECK_NEAR(wp.z, 3.0,  1e-5);                // z из transform всегда
        body->SetEnabled(false);
        wp = go->RenderPosition(0.5f);
        CHECK_NEAR(wp.x, 1.0, 1e-5);                 // override skip'нут
        CHECK_NEAR(wp.y, 2.0, 1e-5);
        CHECK_NEAR(wp.z, 3.0, 1e-5);
    }
}
