// Scene graph: Transform parent-chain, component add/get, Destroy cascade +
// PurgeDestroyed (dangling-ptr safety contract), lifecycle ordering. Pure-cpu.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderLayerMask.h>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {
constexpr double kPi = 3.14159265358979323846;
void NearVec(Vec2 a, Vec2 b, double eps) { CHECK_NEAR(a.x, b.x, eps); CHECK_NEAR(a.y, b.y, eps); }

struct ProbeComp : Component { int attach = 0; void OnAttach() override { ++attach; } };

struct ProbeGO : GameObject {
    int initN = 0, startN = 0, updateN = 0, lateN = 0;
    void OnInit() override   { ++initN; }
    void OnStart() override  { ++startN; }
    void OnUpdate(float) override     { ++updateN; }
    void OnLateUpdate(float) override { ++lateN; }
};
}

void RunSceneGraphTests() {
    Test::Suite s("SceneGraph");

    // ---------- Transform local/world composition (Quat-rotation) ----------
    { // root: world == local
        GameObject go;
        go.transform.localPosition = { 5, 2, 0 };
        go.transform.SetLocalRotation2D(0.3f);
        NearVec(go.transform.position(), Vec2(5, 2), 1e-6);
        CHECK_NEAR(go.transform.Rotation2D(), 0.3, 1e-6);
    }
    { // child of rotated parent
        GameObject parent, child;
        parent.transform.SetLocalRotation2D((float)(kPi / 2));
        child.transform.localPosition = { 2, 0, 0 };
        child.SetParent(&parent);
        NearVec(child.transform.position(), Vec2(0, 2), 1e-4);
    }
    { // child of scaled parent
        GameObject parent, child;
        parent.transform.localScale = { 2, 2, 1 };
        child.transform.localPosition = { 1, 0, 0 };
        child.SetParent(&parent);
        NearVec(child.transform.position(), Vec2(2, 0), 1e-5);
    }
    { // scale + rotation chain down 3 levels
        GameObject gp, p, c;
        gp.transform.localScale = { 2, 2, 1 };
        p.transform.localScale = { 3, 3, 1 };
        p.SetParent(&gp);
        NearVec(p.transform.scale(), Vec2(6, 6), 1e-5);
        gp.transform.SetLocalRotation2D((float)(kPi / 4));
        p.transform.SetLocalRotation2D((float)(kPi / 4));
        c.SetParent(&p);
        CHECK_NEAR(c.transform.Rotation2D(), kPi / 2, 1e-5);
    }
    { // SetPosition round-trip through rotated+scaled parent
        GameObject parent, child;
        parent.transform.SetLocalRotation2D(0.7f);
        parent.transform.localScale = { 2, 3, 1 };
        parent.transform.localPosition = { 4, -1, 0 };
        child.SetParent(&parent);
        // {9, 5} brace-init -> SetPosition(Vec2) overload -> preserves z=0
        child.transform.SetPosition({ 9, 5 });
        NearVec(child.transform.position(), Vec2(9, 5), 1e-4);
    }
    { // Quat-rotation: identity default
        GameObject go;
        const Quat q = go.transform.rotation();
        CHECK_NEAR(q.x, 0.0, 1e-6);
        CHECK_NEAR(q.y, 0.0, 1e-6);
        CHECK_NEAR(q.z, 0.0, 1e-6);
        CHECK_NEAR(q.w, 1.0, 1e-6);
        CHECK_NEAR(go.transform.Rotation2D(), 0.0, 1e-6);
    }
    { // Quat-rotation: SetRotation(Quat) round-trip через Rotation2D
        GameObject go;
        const float ang = 1.234f;
        go.transform.SetRotation(Quat::FromAxisAngle(Vec3{0,0,1}, ang));
        CHECK_NEAR(go.transform.Rotation2D(), ang, 1e-5);
    }
    { // Hierarchy quat compose: child world.rot = parent.rot * local.rot
        GameObject parent, child;
        parent.transform.SetLocalRotation2D((float)(kPi / 3));
        child.transform.SetLocalRotation2D((float)(kPi / 6));
        child.SetParent(&parent);
        CHECK_NEAR(child.transform.Rotation2D(), kPi / 2, 1e-5);
    }
    { // eulerAngles roundtrip (DEGREES, Unity-parity, XYZ Euler)
        GameObject go;
        // Чистый Z-set: только roll = 30°
        go.transform.SetLocalEulerAngles(Vec3{ 0.0f, 0.0f, 30.0f });
        const Vec3 e = go.transform.localEulerAngles();
        CHECK_NEAR(e.x, 0.0, 1e-3);
        CHECK_NEAR(e.y, 0.0, 1e-3);
        CHECK_NEAR(e.z, 30.0, 1e-3);
        CHECK_NEAR(go.transform.LocalRotation2D(), 30.0f * 3.14159265358979323846 / 180.0, 1e-5);
    }
    { // Direction helpers (RH-convention): identity → forward=-Z, right=+X, up=+Y
        GameObject go;
        const Vec3 f = go.transform.forward();
        const Vec3 r = go.transform.right();
        const Vec3 u = go.transform.up();
        CHECK_NEAR(f.x, 0.0, 1e-5); CHECK_NEAR(f.y, 0.0, 1e-5); CHECK_NEAR(f.z, -1.0, 1e-5);
        CHECK_NEAR(r.x, 1.0, 1e-5); CHECK_NEAR(r.y, 0.0, 1e-5); CHECK_NEAR(r.z,  0.0, 1e-5);
        CHECK_NEAR(u.x, 0.0, 1e-5); CHECK_NEAR(u.y, 1.0, 1e-5); CHECK_NEAR(u.z,  0.0, 1e-5);
    }
    { // Z-axis 90° rotation: right→+Y, up→-X, forward стабилен (-Z)
        GameObject go;
        go.transform.SetLocalRotation2D((float)(kPi / 2));
        const Vec3 f = go.transform.forward();
        const Vec3 r = go.transform.right();
        const Vec3 u = go.transform.up();
        CHECK_NEAR(f.z, -1.0, 1e-5);  // forward stable under Z-rotation
        CHECK_NEAR(r.x,  0.0, 1e-5); CHECK_NEAR(r.y,  1.0, 1e-5);
        CHECK_NEAR(u.x, -1.0, 1e-5); CHECK_NEAR(u.y,  0.0, 1e-5);
    }
    { // Unity-parity Quat::Euler (DEGREES) - идентично FromEuler в радианах
        const Quat qA = Quat::Euler(0.0f, 0.0f, 90.0f);
        const Quat qB = Quat::FromEuler(0.0f, 0.0f, (float)(kPi / 2));
        CHECK_NEAR(qA.x, qB.x, 1e-5);
        CHECK_NEAR(qA.y, qB.y, 1e-5);
        CHECK_NEAR(qA.z, qB.z, 1e-5);
        CHECK_NEAR(qA.w, qB.w, 1e-5);
        // Vec3 overload идентичен скаляр-форме
        const Quat qC = Quat::Euler(Vec3{ 30.0f, 60.0f, 90.0f });
        const Quat qD = Quat::Euler(30.0f, 60.0f, 90.0f);
        CHECK_NEAR(qC.x, qD.x, 1e-6);
        CHECK_NEAR(qC.w, qD.w, 1e-6);
    }
    { // Unity-parity Quat::AngleAxis (DEGREES) ≡ FromAxisAngle в радианах
        const Quat qA = Quat::AngleAxis(45.0f, Vec3{ 0, 0, 1 });
        const Quat qB = Quat::FromAxisAngle(Vec3{ 0, 0, 1 }, (float)(kPi / 4));
        CHECK_NEAR(qA.x, qB.x, 1e-5);
        CHECK_NEAR(qA.y, qB.y, 1e-5);
        CHECK_NEAR(qA.z, qB.z, 1e-5);
        CHECK_NEAR(qA.w, qB.w, 1e-5);
        // Применение к Transform - Unity идиома
        GameObject go;
        go.transform.SetRotation(Quat::Euler(0, 0, 30));
        CHECK_NEAR(go.transform.Rotation2D(), 30.0f * 3.14159265358979323846 / 180.0, 1e-5);
    }
    { // Vec3-API preserve-z contract: SetPosition(Vec2) сохраняет z,
      // SetPosition(Vec3) перезаписывает z, SetZ() меняет только z.
        GameObject go;
        go.transform.localPosition = { 5, 2, 0.5f };
        CHECK_NEAR(go.transform.position().z, 0.5, 1e-6);
        // Vec3 overload - полная перезапись XYZ.
        go.transform.SetPosition(Math::Vec3{ 1, 2, 0.9f });
        CHECK_NEAR(go.transform.position().z, 0.9, 1e-6);
        // {x, y} brace-init -> Vec2 overload -> preserves z=0.9 (НЕ zero).
        go.transform.SetPosition({ 7, 8 });
        CHECK_NEAR(go.transform.position().x, 7.0, 1e-6);
        CHECK_NEAR(go.transform.position().y, 8.0, 1e-6);
        CHECK_NEAR(go.transform.position().z, 0.9, 1e-6);  // preserved!
        // SetZ shortcut - только z, XY не трогается.
        go.transform.SetZ(0.3f);
        CHECK_NEAR(go.transform.position().x, 7.0, 1e-6);
        CHECK_NEAR(go.transform.position().z, 0.3, 1e-6);
    }

    // ---------- Component add/get (dynamic_cast, not typeid-exact) ----------
    {
        GameObject go, empty;
        auto* pc = go.AddComponent<ProbeComp>();
        CHECK(pc->attach == 1);                       // OnAttach once
        CHECK(go.GetComponent<ProbeComp>() == pc);
        CHECK(go.GetComponent<Component>() == pc);     // base dynamic_cast up-match
        CHECK(empty.GetComponent<ProbeComp>() == nullptr);
        CHECK(pc->gameObject == &go);
    }

    // ---------- Destroy cascade + PurgeDestroyed (safety contract) ----------
    {
        Scene scene;
        auto* p = scene.Instantiate<GameObject>();
        auto* c = scene.Instantiate<GameObject>();
        c->SetParent(p);
        CHECK(scene.ObjectCount() == 0);              // still pending pre-Update
        scene.Update(0.016f);                          // FlushPending
        CHECK(scene.ObjectCount() == 2);
        p->Destroy();
        CHECK(!p->IsAlive());                          // cascade marks parent...
        CHECK(!c->IsAlive());                          // ...and descendant immediately
        scene.Update(0.016f);                          // PurgeDestroyed
        CHECK(scene.ObjectCount() == 0);
    }
    {
        Scene scene;
        auto* p = scene.Instantiate<GameObject>();
        auto* c = scene.Instantiate<GameObject>();
        c->SetParent(p);
        scene.Update(0.016f);
        c->Destroy();                                  // destroy child only
        scene.Update(0.016f);
        CHECK(scene.ObjectCount() == 1);
        CHECK(p->IsAlive());
        CHECK(p->GetChildren().empty());               // child unlinked from parent
    }

    // ---------- Lifecycle ordering ----------
    {
        Scene scene;
        auto* g = scene.Instantiate<ProbeGO>();
        CHECK(g->initN == 1);                          // OnInit at Instantiate
        CHECK(g->startN == 0 && g->updateN == 0);      // not started pre-Update
        scene.Update(0.016f);
        CHECK(g->startN == 1 && g->updateN == 1 && g->lateN == 1);
        scene.Update(0.016f);
        CHECK(g->startN == 1);                         // OnStart only once
        CHECK(g->updateN == 2 && g->lateN == 2);
    }

    // ---------- FindObjectsOfType / GetRootGameObjects ----------
    {
        Scene scene;
        auto* a = scene.Instantiate<GameObject>();
        auto* b = scene.Instantiate<ProbeGO>();
        scene.Update(0.016f);
        CHECK(scene.FindObjectsOfType<GameObject>().size() == 2);
        CHECK(scene.FindObjectsOfType<ProbeGO>().size() == 1);
        b->SetParent(a);
        auto roots = scene.GetRootGameObjects();
        CHECK(roots.size() == 1 && roots[0] == a);     // parented child excluded
    }

    // ---------- FindComponentsOfType (Camera is a Component, not a GameObject) ----------
    // Regression: RenderCameraTargets разбирал камеры через FindObjectsOfType<Camera>,
    // который кастит GameObject'ы → пусто (Camera - Component) → target-камеры не
    // рендерились (чёрная мини-карта). FindComponentsOfType сканит компоненты.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->AddComponent<Camera>(10.0f);
        scene.Update(0.016f);
        CHECK(scene.FindObjectsOfType<Camera>().empty());          // GameObject-cast промахивается
        CHECK(scene.FindComponentsOfType<Camera>().size() == 1);   // component-скан находит
    }

    // ---------- CameraManager: register-on-attach + re-enable ordering ----------
    // Источник камер для Render::RenderPipeline (вместо per-frame скана). Mirror
    // RendererManager: register на attach, lazy-null на SetActive(false), re-
    // register в ХВОСТ на SetActive(true) (документированный enum-order сдвиг).
    {
        Scene scene;
        auto* goA = scene.Instantiate<GameObject>(); auto* a = goA->AddComponent<Camera>(2.0f);
        auto* goB = scene.Instantiate<GameObject>(); auto* b = goB->AddComponent<Camera>(2.0f);
        scene.Update(0.016f);                       // flush -> OnAttach -> register
        scene.CameraMgr().Compact();
        CHECK(scene.CameraMgr().Active().size() == 2);
        CHECK(scene.CameraMgr().Active()[0] == a && scene.CameraMgr().Active()[1] == b); // instantiate order

        goA->SetActive(false);                      // cascade -> OnHierarchyActivityChanged(false) -> unregister
        scene.CameraMgr().Compact();
        CHECK(scene.CameraMgr().Active().size() == 1 && scene.CameraMgr().Active()[0] == b);

        goA->SetActive(true);                       // re-register в хвост
        scene.CameraMgr().Compact();
        CHECK(scene.CameraMgr().Active().size() == 2);
        CHECK(scene.CameraMgr().Active()[0] == b && scene.CameraMgr().Active()[1] == a); // A теперь последний
    }

    // ---------- RenderLayerMask: registry + masks + bit guard (render-only) ----------
    {
        using LM = RenderLayerMask;
        CHECK(LM::NameToLayer("Default") == 0);
        CHECK(LM::NameToLayer("UI") == LM::kUI);
        CHECK(LM::NameToLayer("Nope") == -1);
        CHECK(LM::NameToLayer("") == -1);                  // пустое имя не матчит
        CHECK(LM::LayerToName(0) == "Default" && LM::LayerToName(LM::kUI) == "UI");
        CHECK(LM::LayerToName(99).empty());                // OOB
        LM::SetLayerName(8, "Enemy");
        CHECK(LM::NameToLayer("Enemy") == 8 && LM::LayerToName(8) == "Enemy");

        CHECK(LM::Everything().value == 0xFFFFFFFFu);
        CHECK(LM::Nothing().value == 0u);
        CHECK(LM::Bit(-1) == 0u && LM::Bit(32) == 0u);     // UB-guard на сдвиг
        CHECK(LM::Bit(0) == 1u && LM::Bit(5) == (1u << 5));
        CHECK(LM::GetMask({ "Default", "UI" }).value == (1u | (1u << LM::kUI)));
        CHECK(LM::GetMask({ "Nope" }).value == 0u);        // unknown -> warn+skip

        // Точная логика gate'а Scene::Render: (mask & (1u << (layer & 31))).
        const std::uint32_t all   = LM::Everything();
        const std::uint32_t noUI  = ~LM::GetMask({ "UI" });
        CHECK((all  & (1u << (LM::kDefault & 31))) != 0u); // default видим всегда
        CHECK((all  & (1u << (LM::kUI      & 31))) != 0u); // UI видим под all
        CHECK((noUI & (1u << (LM::kDefault & 31))) != 0u); // default виден
        CHECK((noUI & (1u << (LM::kUI      & 31))) == 0u); // UI отсечён
    }
}
