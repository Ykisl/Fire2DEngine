#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Core/FixedStepAccumulator.h>
#include <Fire2D/Core/FramePacer.h>
#include <Fire2D/Core/MainThreadDispatcher.h>

using namespace Fire2D;

void RunFrameTests() {
    {
        Test::Suite s("FramePacer");
        detail::FramePacer p;
        p.Initialize(0.0, 0);
        p.ResetClock(10.0);
        p.BeginFrame(VsyncMode::Off, false, 1.0);
        CHECK_NEAR(p.MeasureDeltaTime(10.01), 0.01, 1e-6);
        CHECK(!p.SoftPacingActive());
        p.BeginFrame(VsyncMode::Off, false, 1.01);
        CHECK(p.MeasureDeltaTime(10.0) == 0.0f);

        p.Initialize(60.0, 0);
        p.ResetClock(100.0);
        p.BeginFrame(VsyncMode::Hardware, true, 1.0);
        CHECK(!p.SoftPacingActive());
        CHECK_NEAR(p.MeasureDeltaTime(100.018), 1.0 / 60, 1e-6);
        p.BeginFrame(VsyncMode::Hardware, true, 1.05);
        CHECK_NEAR(p.MeasureDeltaTime(100.05), 2.0 / 60, 1e-6);

        // Ровно 32 быстрых интервала включают software fallback.
        for (int i = 1; i <= 31; ++i)
            p.BeginFrame(VsyncMode::Hardware, true, 1.05 + i * 0.001);
        CHECK(!p.VsyncOverrideLatched());
        p.BeginFrame(VsyncMode::Hardware, true, 1.082);
        CHECK(p.VsyncOverrideLatched() && p.SoftPacingActive());
        CHECK_NEAR(p.MeasureDeltaTime(100.05), 0.001, 1e-6);
        p.BeginFrame(VsyncMode::Hardware, false, 1.1);
        CHECK(!p.VsyncOverrideLatched() && p.SoftPacingActive());

        p.SetTargetFps(30);
        CHECK_NEAR(p.TargetInterval(), 1.0 / 30, 1e-9);
        p.BeginFrame(VsyncMode::Off, false, 1.13);
        CHECK(p.SoftPacingActive());
        CHECK_NEAR(p.MeasureDeltaTime(100.2), 0.03, 1e-6);
        p.SetTargetFps(-1);
        CHECK(p.TargetFps() == 0);
        CHECK_NEAR(p.TargetInterval(), 1.0 / 60, 1e-9);
        p.BeginFrame(VsyncMode::Software, true, 1.15);
        CHECK(p.SoftPacingActive());
        CHECK_NEAR(p.MeasureDeltaTime(100.2), 0.02, 1e-6);

        // Минута в фоне не должна попасть ни в wall-clock, ни в device dt.
        p.SetTargetFps(30);
        p.ResetClock(160.2);
        p.BeginFrame(VsyncMode::Off, true, 61.15);
        CHECK_NEAR(p.MeasureDeltaTime(160.21), 1.0 / 30, 1e-6);
        p.BeginFrame(VsyncMode::Off, true, 61.18);
        CHECK_NEAR(p.MeasureDeltaTime(160.24), 0.03, 1e-6);
        p.Initialize(0.0, 0);
        p.ResetClock(10.0);
        p.BeginFrame(VsyncMode::Hardware, true, 1.0);
        p.MeasureDeltaTime(10.02);
        p.ResetClock(70.0);
        p.BeginFrame(VsyncMode::Hardware, true, 61.0);
        CHECK_NEAR(p.MeasureDeltaTime(70.012), 0.012, 1e-6);
    }
    {
        Test::Suite s("FixedStepAccumulator");
        detail::FixedStepAccumulator a;
        CHECK_NEAR(a.Advance(0.0198f, 0.02f, 0), 0.02, 1e-6);
        CHECK(a.ConsumeStep());
        CHECK(!a.ConsumeStep());
        a.Advance(3.0f / 165, 0.02f, 0);
        CHECK(!a.ConsumeStep());
        CHECK_NEAR(a.Alpha(), 3.0 / 165 / 0.02, 1e-6);
        // SmoothDeltaTime видит полное время, симуляция догоняет только до maxDt.
        CHECK_NEAR(a.Advance(1.0f, 0.02f, 0.04f), 1.0, 1e-6);
        CHECK(a.ConsumeStep());
        CHECK(a.ConsumeStep());
        CHECK(!a.ConsumeStep());
        CHECK_NEAR(a.Alpha(), 3.0 / 165 / 0.02, 1e-6);
    }
    {
        Test::Suite s("MainThreadDispatcher");
        detail::MainThreadDispatcher d;
        int order = 0;
        d.Post({});
        d.Post([&] {
            order = 1;
            d.Post([&] { order = order * 10 + 3; });
        });
        d.Post([&] { order = order * 10 + 2; });
        d.ExecutePending();
        CHECK(order == 12);
        d.ExecutePending();
        CHECK(order == 123);
    }
}
