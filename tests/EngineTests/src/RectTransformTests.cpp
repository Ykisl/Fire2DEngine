// RectTransform GetRect() anchor/pivot/sizeDelta/scale math (no-parent =>
// 1920x1080 fallback rect). Verified KAT values. Pure-cpu.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/UI/RectTransform.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Math/Rect.h>
#include <Fire2D/Math/Vec2.h>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;

namespace {
void CheckRect(const Rect& r, double x, double y, double w, double h, double eps = 1e-3) {
    CHECK_NEAR(r.x, x, eps); CHECK_NEAR(r.y, y, eps);
    CHECK_NEAR(r.width, w, eps); CHECK_NEAR(r.height, h, eps);
}
}

void RunRectTransformTests() {
    Test::Suite s("RectTransform");

    // ---------- centered (1920x1080 fallback parent) ----------
    {
        GameObject go;
        auto* rt = go.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0.5f, 0.5f };
        rt->sizeDelta = { 200, 60 };
        rt->anchoredPosition = { 0, 0 };
        CheckRect(rt->GetRect(), 860, 510, 200, 60);
        CHECK_NEAR(rt->position().x, 960, 1e-3);   // pivot world point
        CHECK_NEAR(rt->position().y, 540, 1e-3);
        CHECK_NEAR(rt->size().x, 200, 1e-3);
        CHECK_NEAR(rt->size().y, 60, 1e-3);
    }
    // ---------- top-left anchored ----------
    {
        GameObject go;
        auto* rt = go.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 1 };
        rt->sizeDelta = { 100, 40 };
        rt->anchoredPosition = { 20, -20 };
        CheckRect(rt->GetRect(), 20, 1020, 100, 40);
    }
    // ---------- full stretch, pad 10 ----------
    {
        GameObject go;
        auto* rt = go.AddComponent<RectTransform>();
        rt->anchorMin = { 0, 0 }; rt->anchorMax = { 1, 1 };
        rt->pivot = { 0.5f, 0.5f };
        rt->sizeDelta = { -20, -20 };
        rt->anchoredPosition = { 0, 0 };
        CheckRect(rt->GetRect(), 10, 10, 1900, 1060);
    }
    // ---------- bottom stretch ----------
    {
        GameObject go;
        auto* rt = go.AddComponent<RectTransform>();
        rt->anchorMin = { 0, 0 }; rt->anchorMax = { 1, 0 };
        rt->pivot = { 0.5f, 0 };
        rt->sizeDelta = { 0, 80 };
        rt->anchoredPosition = { 0, 30 };
        CheckRect(rt->GetRect(), 0, 30, 1920, 80);
    }
    // ---------- localScale about pivot ----------
    {
        GameObject go;
        auto* rt = go.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0.5f, 0.5f };
        rt->sizeDelta = { 200, 60 };
        rt->anchoredPosition = { 0, 0 };
        rt->localScale = { 2, 2 };
        CheckRect(rt->GetRect(), 760, 480, 400, 120);   // grows about pivot (960,540)
    }
    // ---------- nested: child resolves against parent rect ----------
    {
        GameObject parent, child;
        auto* prt = parent.AddComponent<RectTransform>();
        prt->anchorMin = prt->anchorMax = prt->pivot = { 0.5f, 0.5f };
        prt->sizeDelta = { 400, 400 };          // parent rect centered
        child.SetParent(&parent);
        auto* crt = child.AddComponent<RectTransform>();
        crt->anchorMin = crt->anchorMax = crt->pivot = { 0.5f, 0.5f };
        crt->sizeDelta = { 100, 100 };
        crt->anchoredPosition = { 0, 0 };
        Rect pr = prt->GetRect();
        Rect cr = crt->GetRect();
        // child centered within parent: same center as parent
        CHECK_NEAR(cr.x + cr.width / 2, pr.x + pr.width / 2, 1e-2);
        CHECK_NEAR(cr.y + cr.height / 2, pr.y + pr.height / 2, 1e-2);
        CheckRect(cr, pr.x + 150, pr.y + 150, 100, 100, 1e-2);
    }
}
