#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Input/Input.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/UI/Button.h>
#include <Fire2D/UI/Canvas.h>
#include <Fire2D/UI/EventSystem.h>
#include <Fire2D/UI/RectTransform.h>

using namespace Fire2D;
using namespace Fire2D::Input;
using namespace Fire2D::UI;

namespace {

void ResetTouches() {
    Input::detail::ResetTouchInput();
    Input::detail::BeginFrame();
}

} // namespace

void RunTouchTests() {
    Test::Suite s("Touch / primary mouse");
    ResetTouches();

    Input::detail::OnTouch(1, 10, 20, TouchPhase::Began);
    CHECK(TouchCount() == 1);
    CHECK(GetTouch(0).id == 1 && GetTouch(0).phase == TouchPhase::Began);
    CHECK(MousePosition().x == 10.0f && MousePosition().y == 20.0f);
    CHECK(IsMouseDown(MouseButton::Left));
    CHECK(IsMousePressed(MouseButton::Left));

    Input::detail::OnTouch(2, 100, 100, TouchPhase::Began);
    CHECK(TouchCount() == 2);
    CHECK(MousePosition().x == 10.0f && MousePosition().y == 20.0f);

    Input::detail::BeginFrame();
    Input::detail::OnTouch(1, 15, 25, TouchPhase::Moved);
    const Touch* primary = FindTouch(1);
    CHECK(primary && primary->phase == TouchPhase::Moved);
    CHECK(primary && primary->deltaPosition.x == 5.0f && primary->deltaPosition.y == 5.0f);
    CHECK(MousePosition().x == 15.0f && MousePosition().y == 25.0f);

    Input::detail::BeginFrame();
    CHECK(GetTouch(0).phase == TouchPhase::Stationary);
    CHECK(GetTouch(0).deltaPosition.x == 0.0f && GetTouch(0).deltaPosition.y == 0.0f);
    CHECK(MouseDelta().x == 5.0f && MouseDelta().y == 5.0f);

    Input::detail::OnTouch(1, 20, 30, TouchPhase::Ended);
    CHECK(!IsMouseDown(MouseButton::Left));
    CHECK(IsMouseReleased(MouseButton::Left));
    CHECK(TouchCount() == 2 && FindTouch(1)->phase == TouchPhase::Ended);

    Input::detail::OnTouch(2, 110, 110, TouchPhase::Moved);
    CHECK(MousePosition().x == 20.0f && MousePosition().y == 30.0f);
    Input::detail::OnTouch(3, 200, 200, TouchPhase::Began);
    CHECK(!IsMouseDown(MouseButton::Left) && !IsMousePressed(MouseButton::Left));

    Input::detail::BeginFrame();
    CHECK(TouchCount() == 2 && FindTouch(1) == nullptr);
    Input::detail::OnTouch(2, 110, 110, TouchPhase::Ended);
    Input::detail::OnTouch(3, 200, 200, TouchPhase::Ended);
    Input::detail::BeginFrame();
    CHECK(TouchCount() == 0);

    Input::detail::OnTouch(4, 40, 50, TouchPhase::Began);
    CHECK(IsMouseDown(MouseButton::Left) && IsMousePressed(MouseButton::Left));
    CHECK(MousePosition().x == 40.0f && MousePosition().y == 50.0f);
    Input::detail::OnTouch(4, 40, 50, TouchPhase::Canceled);
    CHECK(!IsMouseDown(MouseButton::Left) && IsMouseReleased(MouseButton::Left));
    Input::detail::BeginFrame();
    CHECK(TouchCount() == 0);

    CHECK(GetTouch(-1).id == -1 && GetTouch(100).id == -1);
    CHECK(FindTouch(99) == nullptr);
}

void RunTouchFastTapTest() {
    Test::Suite s("Touch / fast tap");
    ResetTouches();
    Input::detail::OnTouch(10, 300, 400, TouchPhase::Began);
    Input::detail::OnTouch(10, 300, 400, TouchPhase::Ended);
    CHECK(IsMousePressed(MouseButton::Left));
    CHECK(IsMouseReleased(MouseButton::Left));
    CHECK(!IsMouseDown(MouseButton::Left));
    CHECK(TouchCount() == 1 && GetTouch(0).phase == TouchPhase::Ended);
    Input::detail::BeginFrame();
    CHECK(TouchCount() == 0);
    CHECK(!IsMousePressed(MouseButton::Left) && !IsMouseReleased(MouseButton::Left));
}

void RunTouchTapSlopTest() {
    Test::Suite s("Touch / tap slop UI");
    ResetTouches();
    Scene scene;
    auto* canvas = scene.Instantiate<Canvas>();
    auto* buttonObject = scene.Instantiate<GameObject>();
    auto* rt = buttonObject->AddComponent<RectTransform>();
    rt->anchorMin = rt->anchorMax = rt->pivot = { 0, 0 };
    rt->sizeDelta = { 40, 40 };
    buttonObject->SetParent(canvas);
    auto* button = buttonObject->AddComponent<Button>();
    auto* events = scene.Instantiate<EventSystem>();
    int clicks = 0;
    button->onClick = [&] { ++clicks; };
    scene.Update(0.0f);

    Input::detail::OnTouch(20, 0, 0, TouchPhase::Began);
    Input::detail::OnTouch(20, 5, 0, TouchPhase::Moved);
    Input::detail::OnTouch(20, 5, 0, TouchPhase::Ended);
    events->OnUpdate(0.0f);
    CHECK(clicks == 1);

    Input::detail::BeginFrame();
    Input::detail::OnTouch(21, 0, 0, TouchPhase::Began);
    Input::detail::OnTouch(21, 30, 0, TouchPhase::Moved);
    Input::detail::OnTouch(21, 30, 0, TouchPhase::Ended);
    events->OnUpdate(0.0f);
    CHECK(clicks == 1);

    Input::detail::BeginFrame();
    Input::detail::OnTouch(22, 0, 0, TouchPhase::Began);
    Input::detail::OnTouch(22, 0, 0, TouchPhase::Canceled);
    events->OnUpdate(0.0f);
    CHECK(clicks == 1);
    ResetTouches();
}
