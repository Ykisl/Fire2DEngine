// HDRColor (цвет + стопы) и CPU-эталон финальной обработки кадра
// (Graphics::Tonemap / GradeColor) - то, с чем RenderTests сверяют шейдер.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/ColorPipeline.h>
#include <Fire2D/Graphics/HDRColor.h>
#include <Fire2D/Graphics/PostProcess/Bloom.h>
#include <Fire2D/Graphics/PostProcess/ColorAdjustments.h>
#include <Fire2D/Graphics/PostProcess/ColorGrading.h>
#include <Fire2D/Graphics/Volume/VolumeProfile.h>
#include <Fire2D/Graphics/Volume/VolumeStack.h>

#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Graphics;
using Math::Vec3;

namespace {

bool Monotonic(TonemappingMode mode) {
    float prev = -1.0f;
    for (float x = 0.0f; x < 64.0f; x = x * 1.25f + 0.01f) {
        const float y = Tonemap(mode, Vec3{ x, x, x }).x;
        if (y < prev - 1e-5f) return false;
        prev = y;
    }
    return true;
}

} // namespace

void RunHdrTests() {
    Test::Suite s("HDR");
    const bool wasLinear = ColorPipeline::LinearEnabled();

    // ---------- HDRColor ----------
    {
        const HDRColor c(Color{ 1.0f, 0.5f, 0.25f, 0.75f }, 2.0f);
        CHECK_NEAR(c.Scale(), 4.0f, 1e-6f);
        const Color v = c.Value();
        CHECK(v.r == 4.0f && v.g == 2.0f && v.b == 1.0f && v.a == 0.75f);

        ColorPipeline::SetLinearEnabled(false);
        const Color raw = c.ToRender();
        CHECK(raw.r == 4.0f && raw.g == 2.0f && raw.a == 0.75f);
        ColorPipeline::SetLinearEnabled(true);
        const Color lin = c.ToRender();
        CHECK_NEAR(lin.r, 4.0f, 1e-5f);
        CHECK_NEAR(lin.g, SrgbToLinear(0.5f) * 4.0f, 1e-5f);
        CHECK_MSG(lin.a == 0.75f, "alpha is not scaled");

        // FromLinear -> ToRender (linear) - тот же цвет.
        const HDRColor back = HDRColor::FromLinear(Color{ 6.0f, 3.0f, 0.75f, 1.0f });
        CHECK_NEAR(back.intensity, std::log2(6.0f), 1e-5f);
        const Color again = back.ToRender();
        CHECK_NEAR(again.r, 6.0f, 1e-4f);
        CHECK_NEAR(again.g, 3.0f, 1e-4f);
        CHECK_NEAR(again.b, 0.75f, 1e-4f);
        CHECK_MSG(HDRColor::FromLinear(Color{ 0.5f, 0.2f, 0.1f, 1.0f }).intensity == 0.0f,
                  "LDR color keeps 0 stops");
        CHECK(HDRColor{} == HDRColor(Color::White(), 0.0f));
    }

    // ---------- Тонмапперы ----------
    {
        const Vec3 x{ 3.0f, 0.4f, 0.05f };
        const Vec3 none = Tonemap(TonemappingMode::None, x);
        CHECK(none.x == 3.0f && none.y == 0.4f && none.z == 0.05f);
        for (TonemappingMode m : { TonemappingMode::Neutral, TonemappingMode::ACES, TonemappingMode::AgX }) {
            const Vec3 big = Tonemap(m, Vec3{ 1000.0f, 1000.0f, 1000.0f });
            CHECK_MSG(big.x <= 1.001f && big.x > 0.9f, "very bright -> near white, not above 1");
            const Vec3 black = Tonemap(m, Vec3{ 0.0f, 0.0f, 0.0f });
            CHECK_MSG(black.x < 0.01f, "black stays black");
            CHECK_MSG(Monotonic(m), "brighter in -> brighter out");
        }
        // Neutral: средние тона почти как есть (сдвиг теней 0.04).
        const Vec3 mid = Tonemap(TonemappingMode::Neutral, Vec3{ 0.5f, 0.5f, 0.5f });
        CHECK_NEAR(mid.x, 0.46f, 1e-5f);
    }

    // ---------- Цветокоррекция (override'ы объёма -> стек) ----------
    {
        VolumeProfile profile;
        auto&         adj = profile.Add<ColorAdjustments>();
        auto&         bl  = profile.Add<Bloom>();
        VolumeStack   v;
        auto apply = [&] { v.Reset(); v.Apply(profile, 1.0f); };
        apply();
        CHECK_MSG(!IsFinalGradingActive(v), "defaults change nothing");
        const Vec3 x{ 0.3f, 0.6f, 0.9f };
        const Vec3 same = GradeColor(v, x);
        CHECK(same.x == x.x && same.y == x.y && same.z == x.z);

        adj.postExposure.Override(1.0f);
        apply();
        CHECK(IsFinalGradingActive(v));
        CHECK_NEAR(GradeColor(v, x).x, 0.6f, 1e-6f);
        adj.postExposure.Override(0.0f);

        adj.saturation.Override(-100.0f);
        apply();
        const Vec3 grey = GradeColor(v, x);
        CHECK_MSG(std::abs(grey.x - grey.y) < 1e-5f && std::abs(grey.y - grey.z) < 1e-5f,
                  "saturation -100 is grey");
        adj.saturation.Override(0.0f);

        adj.contrast.Override(60.0f);
        apply();
        CHECK_NEAR(GradeColor(v, Vec3{ 0.18f, 0.18f, 0.18f }).x, 0.18f, 1e-5f);
        CHECK_MSG(GradeColor(v, Vec3{ 0.5f, 0.5f, 0.5f }).x > 0.5f, "contrast pushes light tones up");
        adj.contrast.Override(0.0f);

        bl.intensity.Override(0.5f);
        bl.tint.Override(HDRColor(Color::White(), 1.0f));   // x2
        apply();
        CHECK_NEAR(GradeColor(v, Vec3{ 0, 0, 0 }, Vec3{ 1.0f, 0.5f, 0.0f }).x, 1.0f, 1e-5f);
    }

    ColorPipeline::SetLinearEnabled(wasLinear);
}
