// Scene graph: Transform parent-chain, component add/get, Destroy cascade +
// PurgeDestroyed (dangling-ptr safety contract), lifecycle ordering. Pure-cpu.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>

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

    // ---------- Transform local/world composition ----------
    { // root: world == local
        GameObject go;
        go.transform.localPosition = { 5, 2, 0 };
        go.transform.localRotation = 0.3f;
        NearVec(go.transform.position(), Vec2(5, 2), 1e-6);
        CHECK_NEAR(go.transform.rotation(), 0.3, 1e-6);
    }
    { // child of rotated parent
        GameObject parent, child;
        parent.transform.localRotation = (float)(kPi / 2);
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
        gp.transform.localRotation = (float)(kPi / 4);
        p.transform.localRotation = (float)(kPi / 4);
        c.SetParent(&p);
        CHECK_NEAR(c.transform.rotation(), kPi / 2, 1e-5);
    }
    { // SetPosition round-trip through rotated+scaled parent
        GameObject parent, child;
        parent.transform.localRotation = 0.7f;
        parent.transform.localScale = { 2, 3, 1 };
        parent.transform.localPosition = { 4, -1, 0 };
        child.SetParent(&parent);
        // {9, 5} brace-init -> SetPosition(Vec2) overload -> preserves z=0
        child.transform.SetPosition({ 9, 5 });
        NearVec(child.transform.position(), Vec2(9, 5), 1e-4);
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
}
