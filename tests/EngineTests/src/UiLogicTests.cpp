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
}
