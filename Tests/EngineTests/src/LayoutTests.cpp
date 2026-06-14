// Layout groups: PreferredSize for Horizontal/Vertical/Grid. Pure-cpu (needs a
// small GameObject tree, no device). Group declared before kids-vec per block
// so children are destroyed before their parent group.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/UI/Layout/HorizontalLayoutGroup.h>
#include <Fire2D/UI/Layout/VerticalLayoutGroup.h>
#include <Fire2D/UI/Layout/GridLayoutGroup.h>
#include <Fire2D/UI/RectTransform.h>
#include <Fire2D/Scene/GameObject.h>

#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using Math::Vec2;

namespace {
void AddKid(GameObject& group, std::vector<std::unique_ptr<GameObject>>& keep, Vec2 size) {
    auto g = std::make_unique<GameObject>();
    g->AddComponent<RectTransform>()->sizeDelta = size;
    g->SetParent(&group);
    keep.push_back(std::move(g));
}
}

void RunLayoutTests() {
    Test::Suite s("Layout");

    // ---------- Horizontal PreferredSize: sum widths + (n-1)*spacing, max height ----------
    {
        HorizontalLayoutGroup h;
        std::vector<std::unique_ptr<GameObject>> kids;   // destroyed before h
        h.AddComponent<RectTransform>();
        h.spacing = 10.0f;
        AddKid(h, kids, { 100, 60 });
        AddKid(h, kids, { 80, 40 });
        AddKid(h, kids, { 120, 50 });
        Vec2 p = h.PreferredSize();
        CHECK_NEAR(p.x, 320.0, 1e-3);    // 100+80+120 + 2*10
        CHECK_NEAR(p.y, 60.0, 1e-3);     // max
    }

    // ---------- Vertical PreferredSize: max width, sum heights + (n-1)*spacing ----------
    {
        VerticalLayoutGroup v;
        std::vector<std::unique_ptr<GameObject>> kids;
        v.AddComponent<RectTransform>();
        v.spacing = 8.0f;
        AddKid(v, kids, { 100, 60 });
        AddKid(v, kids, { 80, 40 });
        AddKid(v, kids, { 120, 50 });
        Vec2 p = v.PreferredSize();
        CHECK_NEAR(p.x, 120.0, 1e-3);    // max width
        CHECK_NEAR(p.y, 166.0, 1e-3);    // 60+40+50 + 2*8
    }

    // ---------- Grid PreferredSize (Flexible: single row, cols=n) ----------
    {
        GridLayoutGroup g;
        std::vector<std::unique_ptr<GameObject>> kids;
        g.AddComponent<RectTransform>();
        g.cellSize = { 100, 100 };
        g.spacingXY = { 0, 0 };
        AddKid(g, kids, { 1, 1 });
        AddKid(g, kids, { 1, 1 });
        AddKid(g, kids, { 1, 1 });
        Vec2 p = g.PreferredSize();
        CHECK_NEAR(p.x, 300.0, 1e-3);    // 3 * cell.x
        CHECK_NEAR(p.y, 100.0, 1e-3);    // cell.y
    }

    // ---------- empty group ----------
    {
        HorizontalLayoutGroup h;
        h.AddComponent<RectTransform>();
        Vec2 p = h.PreferredSize();
        CHECK_NEAR(p.x, 0.0, 1e-3);      // padding-only (default 0)
        CHECK_NEAR(p.y, 0.0, 1e-3);
    }
}
