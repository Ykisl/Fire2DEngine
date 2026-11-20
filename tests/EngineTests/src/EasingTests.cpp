// Easing: 16 кривых. Endpoints (0->0, 1->1), известные середины, overshoot.
// CubicBezier (CSS / ключи MMD) и имена HumanBodyBones.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Animation/CubicBezier.h>
#include <Fire2D/Animation/Easing.h>
#include <Fire2D/Animation/HumanBodyBones.h>

#include <cmath>
#include <set>
#include <string>

using Fire2D::Animation::Easing;
using Fire2D::Animation::ApplyEasing;

namespace {
constexpr Easing kAll[] = {
    Easing::Linear, Easing::InQuad, Easing::OutQuad, Easing::InOutQuad,
    Easing::InCubic, Easing::OutCubic, Easing::InOutCubic,
    Easing::InSine, Easing::OutSine, Easing::InOutSine,
    Easing::InExpo, Easing::OutExpo, Easing::InOutExpo,
    Easing::OutBack, Easing::OutElastic, Easing::OutBounce,
};
}

void RunEasingTests() {
    Test::Suite s("Easing");

    // Endpoint-инвариант для ВСЕХ кривых: f(0)=0, f(1)=1.
    for (Easing e : kAll) {
        CHECK_NEAR(ApplyEasing(e, 0.0f), 0.0, 1e-5);
        CHECK_NEAR(ApplyEasing(e, 1.0f), 1.0, 1e-5);
    }

    // Linear - тождество.
    CHECK_NEAR(ApplyEasing(Easing::Linear, 0.3f), 0.3, 1e-6);
    CHECK_NEAR(ApplyEasing(Easing::Linear, 0.7f), 0.7, 1e-6);

    // Quad / Cubic известные середины.
    CHECK_NEAR(ApplyEasing(Easing::InQuad,    0.5f), 0.25, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::OutQuad,   0.5f), 0.75, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::InOutQuad, 0.5f), 0.5,  1e-5);
    CHECK_NEAR(ApplyEasing(Easing::InCubic,   0.5f), 0.125, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::OutCubic,  0.5f), 0.875, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::InOutCubic,0.5f), 0.5,  1e-5);

    // Sine.
    CHECK_NEAR(ApplyEasing(Easing::InSine,  0.5f), 0.292893, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::OutSine, 0.5f), 0.707107, 1e-5);
    CHECK_NEAR(ApplyEasing(Easing::InOutSine, 0.5f), 0.5, 1e-5);

    // Expo explicit-guard endpoints.
    CHECK_NEAR(ApplyEasing(Easing::InExpo,  0.0f), 0.0, 1e-6);
    CHECK_NEAR(ApplyEasing(Easing::OutExpo, 1.0f), 1.0, 1e-6);

    // OutBack по дизайну переваливает за 1.0 где-то в (0,1).
    {
        float maxV = 0.0f;
        for (int i = 1; i < 100; ++i) {
            float v = ApplyEasing(Easing::OutBack, i / 100.0f);
            if (v > maxV) maxV = v;
        }
        CHECK_MSG(maxV > 1.0f, "OutBack overshoots above 1.0");
    }

    // OutBounce приземляется ровно на ~1.0 (без explicit-guard на t=1).
    CHECK_NEAR(ApplyEasing(Easing::OutBounce, 1.0f), 1.0, 1e-5);

    // Монотонность не-overshoot кривых: f(0.25) < f(0.75).
    const Easing mono[] = { Easing::InQuad, Easing::OutQuad, Easing::InOutQuad,
                            Easing::InCubic, Easing::OutCubic, Easing::InSine,
                            Easing::OutSine, Easing::InExpo, Easing::OutExpo };
    for (Easing e : mono)
        CHECK(ApplyEasing(e, 0.25f) < ApplyEasing(e, 0.75f));

    // ---------- CubicBezier ----------
    using Fire2D::Animation::CubicBezier;
    const CubicBezier linear{ 0.0f, 0.0f, 1.0f, 1.0f };
    CHECK(linear.IsLinear());
    CHECK_NEAR(linear.Evaluate(0.37f), 0.37, 1e-6);
    // CSS "ease" (0.25, 0.1, 0.25, 1): у браузеров y(0.5) ~ 0.8024.
    const CubicBezier ease{ 0.25f, 0.1f, 0.25f, 1.0f };
    CHECK_NEAR(ease.Evaluate(0.5f), 0.8024, 2e-3);
    CHECK_NEAR(ease.Evaluate(0.0f), 0.0, 1e-6);
    CHECK_NEAR(ease.Evaluate(1.0f), 1.0, 1e-6);
    CHECK_NEAR(ease.Evaluate(-1.0f), 0.0, 1e-6);   // прижим
    // Симметричная кривая: y(0.5) = 0.5, y(t) + y(1 - t) = 1.
    const CubicBezier inOut{ 0.42f, 0.0f, 0.58f, 1.0f };
    CHECK_NEAR(inOut.Evaluate(0.5f), 0.5, 1e-4);
    CHECK_NEAR(inOut.Evaluate(0.2f) + inOut.Evaluate(0.8f), 1.0, 1e-4);
    // Крутая кривая MMD (x1 = 0, y1 = 1 - почти ступенька в начале): монотонна.
    const CubicBezier steep{ 0.0f, 1.0f, 0.0f, 1.0f };
    float prev = 0.0f;
    bool monotone = true;
    for (int i = 1; i <= 50; ++i) {
        const float v = steep.Evaluate(float(i) / 50.0f);
        if (v < prev - 1e-5f) monotone = false;
        prev = v;
    }
    CHECK(monotone);
    CHECK(steep.Evaluate(0.1f) > 0.5f);

    // ---------- HumanBodyBones: имена Unity в обе стороны ----------
    using Fire2D::Animation::HumanBodyBones;
    std::set<std::string> names;
    bool roundTrip = true;
    for (int i = 0; i < int(HumanBodyBones::Count); ++i) {
        const auto name = Fire2D::Animation::HumanBodyBoneName(HumanBodyBones(i));
        names.insert(std::string(name));
        if (name.empty() || Fire2D::Animation::HumanBodyBoneFromName(name) != HumanBodyBones(i)) roundTrip = false;
    }
    CHECK(roundTrip);
    CHECK(names.size() == size_t(HumanBodyBones::Count));
    CHECK(Fire2D::Animation::HumanBodyBoneName(HumanBodyBones::LeftThumbProximal) == "Left Thumb Proximal");
    CHECK(Fire2D::Animation::HumanBodyBoneFromName("Nope") == HumanBodyBones::Count);
    CHECK(Fire2D::Animation::HumanBodyBoneName(HumanBodyBones::Count).empty());
}
