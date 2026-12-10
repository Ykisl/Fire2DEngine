// UI interaction logic: Selectable state machine + Canvas::HitTest (canvas-space,
// topmost-wins, needs IPointerHandler). Pure-cpu (Canvas ctor without OnInit).
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/UI/Selectable.h>
#include <Fire2D/UI/Button.h>
#include <Fire2D/UI/Canvas.h>
#include <Fire2D/UI/RectTransform.h>
#include <Fire2D/Scene/GameObject.h>

using namespace Fire2D;
using namespace Fire2D::UI;
using Selectable_State = Selectable::State;

void RunUiLogicTests() {
    Test::Suite s("UiLogic");

    // ---------- Selectable state machine ----------
    {
        GameObject go;
        auto* sel = go.AddComponent<Selectable>();
        CHECK(sel->CurrentState() == Selectable_State::Normal);
        sel->OnPointerEnter(); CHECK(sel->CurrentState() == Selectable_State::Hover);
        sel->OnPointerExit();  CHECK(sel->CurrentState() == Selectable_State::Normal);
        sel->OnPointerDown();  CHECK(sel->CurrentState() == Selectable_State::Pressed);
        sel->OnPointerUp();    CHECK(sel->CurrentState() == Selectable_State::Normal); // up, not hovered
        sel->OnPointerEnter();
        sel->OnPointerDown();  CHECK(sel->CurrentState() == Selectable_State::Pressed);
        sel->OnPointerUp();    CHECK(sel->CurrentState() == Selectable_State::Hover);  // up while hovered
    }

    // ---------- HitTest: inside/outside, topmost handler ----------
    {
        Canvas canvas;   // NO OnInit (that needs a device)
        GameObject child;
        auto* rt = child.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 0 };
        rt->sizeDelta = { 200, 60 };
        rt->anchoredPosition = { 100, 100 };
        child.AddComponent<Button>();      // Button : Selectable : IPointerHandler
        child.SetParent(&canvas);
        CHECK(canvas.HitTest(Math::Vec2(150, 130)) == &child);  // inside rect {100,100,200,60}
        CHECK(canvas.HitTest(Math::Vec2(0, 0)) == nullptr);     // outside
        CHECK(canvas.HitTest(Math::Vec2(500, 500)) == nullptr);
    }

    // ---------- HitTest: RectTransform without IPointerHandler not hit ----------
    {
        Canvas canvas;
        GameObject child;
        auto* rt = child.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 0 };
        rt->sizeDelta = { 200, 60 };
        rt->anchoredPosition = { 0, 0 };
        child.SetParent(&canvas);          // no Button -> no handler
        CHECK(canvas.HitTest(Math::Vec2(50, 30)) == nullptr);
    }

    // ---------- Hit slop: визуальный rect не меняется, hit area расширяется ----------
    {
        Canvas canvas;
        GameObject child;
        auto* rt = child.AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 0 };
        rt->sizeDelta = { 20, 20 };
        rt->hitSlop = { 10, 8 };
        child.AddComponent<Button>();
        child.SetParent(&canvas);

        const Math::Rect hit = rt->GetHitRect();
        CHECK(hit.x == -10.0f && hit.y == -8.0f);
        CHECK(hit.width == 40.0f && hit.height == 36.0f);
        CHECK(rt->GetRect().width == 20.0f && rt->GetRect().height == 20.0f);
        CHECK(canvas.HitTest(Math::Vec2(-5, 10)) == &child);
        CHECK(canvas.HitTest(Math::Vec2(-11, 10)) == nullptr);
    }

    // ---------- Реальная область важнее чужого hit slop ----------
    {
        Canvas canvas;
        GameObject first;
        auto* a = first.AddComponent<RectTransform>();
        a->anchorMin = a->anchorMax = a->pivot = { 0, 0 };
        a->sizeDelta = { 20, 20 };
        a->hitSlop = { 60, 60 };
        first.AddComponent<Button>();
        first.SetParent(&canvas);

        GameObject second;
        auto* b = second.AddComponent<RectTransform>();
        b->anchorMin = b->anchorMax = b->pivot = { 0, 0 };
        b->sizeDelta = { 20, 20 };
        b->anchoredPosition = { 30, 0 };
        second.AddComponent<Button>();
        second.SetParent(&canvas);
        CHECK(canvas.HitTest(Math::Vec2(35, 10)) == &second);
    }

    // ---------- Пересекающийся slop: выбирается ближайший визуальный rect ----------
    {
        Canvas canvas;
        GameObject leftObject;
        auto* left = leftObject.AddComponent<RectTransform>();
        left->anchorMin = left->anchorMax = left->pivot = { 0, 0 };
        left->sizeDelta = { 20, 20 };
        left->hitSlop = { 50, 50 };
        leftObject.AddComponent<Button>();
        leftObject.SetParent(&canvas);

        GameObject rightObject;
        auto* right = rightObject.AddComponent<RectTransform>();
        right->anchorMin = right->anchorMax = right->pivot = { 0, 0 };
        right->sizeDelta = { 20, 20 };
        right->anchoredPosition = { 100, 0 };
        right->hitSlop = { 50, 50 };
        rightObject.AddComponent<Button>();
        rightObject.SetParent(&canvas);

        CHECK(canvas.HitTest(Math::Vec2(65, 10)) == &rightObject);
        CHECK(canvas.HitTest(Math::Vec2(25, 10)) == &leftObject);
    }
}
