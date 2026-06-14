// Tween core tick: linear/eased progress, delay, lazy start-capture, loops,
// KillAll isolation. TweenManager is a process-global singleton -> KillAll between.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Animation/Tween.h>
#include <Fire2D/Animation/TweenManager.h>
#include <Fire2D/Animation/TweenHandle.h>
#include <Fire2D/Animation/Easing.h>

using namespace Fire2D;
using namespace Fire2D::Animation;

void RunTweenTests() {
    Test::Suite s("Tween");
    auto& tm = TweenManager::Instance();

    // ---------- basic linear ValueTo ----------
    {
        tm.KillAll();
        float v = 0.0f;
        Tween::ValueTo(v, 10.0f, 1.0f);          // Linear default
        CHECK(tm.ActiveCount() == 1);
        tm.Tick(0.5f); CHECK_NEAR(v, 5.0, 1e-4);
        tm.Tick(0.5f); CHECK_NEAR(v, 10.0, 1e-4);
        CHECK(tm.ActiveCount() == 0);            // completed, removed
    }

    // ---------- lazy start-capture (start snapped at first apply) ----------
    {
        tm.KillAll();
        float v = 4.0f;
        Tween::ValueTo(v, 10.0f, 1.0f);
        tm.Tick(0.5f); CHECK_NEAR(v, 7.0, 1e-4);  // 4 + (10-4)*0.5
    }

    // ---------- eased ----------
    {
        tm.KillAll();
        float v = 0.0f;
        Tween::ValueTo(v, 10.0f, 1.0f).SetEase(Easing::OutQuad);
        tm.Tick(0.5f);
        CHECK_NEAR(v, 10.0 * ApplyEasing(Easing::OutQuad, 0.5f), 1e-4); // 7.5
    }

    // ---------- delay ----------
    {
        tm.KillAll();
        float v = 0.0f;
        Tween::ValueTo(v, 10.0f, 1.0f).SetDelay(0.5f);
        tm.Tick(0.5f); CHECK_NEAR(v, 0.0, 1e-4);  // still in delay
        tm.Tick(0.5f); CHECK_NEAR(v, 5.0, 1e-4);  // half of main duration
    }

    // ---------- zero-duration snaps to target ----------
    {
        tm.KillAll();
        float v = 0.0f;
        Tween::ValueTo(v, 42.0f, 0.0f);
        tm.Tick(0.016f);
        CHECK_NEAR(v, 42.0, 1e-4);
        CHECK(tm.ActiveCount() == 0);
    }

    // ---------- KillAll isolation ----------
    {
        tm.KillAll();
        float a = 0.0f;
        Tween::ValueTo(a, 100.0f, 10.0f);
        CHECK(tm.ActiveCount() == 1);
        tm.KillAll();
        CHECK(tm.ActiveCount() == 0);
        tm.Tick(1.0f);
        CHECK_NEAR(a, 0.0, 1e-9);                 // killed -> never applied
    }

    tm.KillAll();   // leave global clean
}
