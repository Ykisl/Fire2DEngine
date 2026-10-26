// Color: Hex (0xRRGGBBAA), WithAlpha, Lerp, named, Vec4-conv + sRGB<->linear
// + ColorPipeline::ToRender toggle (global state - save/restore).
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>

using Fire2D::Color;
using Fire2D::Graphics::ColorPipeline;

namespace {
void NearColor(Color a, Color b, double eps) {
    CHECK_NEAR(a.r, b.r, eps); CHECK_NEAR(a.g, b.g, eps);
    CHECK_NEAR(a.b, b.b, eps); CHECK_NEAR(a.a, b.a, eps);
}
}

void RunColorTests() {
    Test::Suite s("Color");

    // ---------- Hex 0xRRGGBBAA ----------
    NearColor(Color::Hex(0xFF000000u), Color(1, 0, 0, 0), 1e-6);
    NearColor(Color::Hex(0x00FF00FFu), Color(0, 1, 0, 1), 1e-6);
    NearColor(Color::Hex(0x0000FFFFu), Color(0, 0, 1, 1), 1e-6);
    NearColor(Color::Hex(0xFFFFFFFFu), Color(1, 1, 1, 1), 1e-6);
    NearColor(Color::Hex(0x80C0FFFFu), Color(128/255.0f, 192/255.0f, 1, 1), 1e-5);
    // 3-byte overload (0xRRGGBB + alpha).
    NearColor(Color::Hex(0x80C0FFu, 0.5f), Color(128/255.0f, 192/255.0f, 1, 0.5f), 1e-5);

    // ---------- WithAlpha / Lerp / named ----------
    NearColor(Color::Red().WithAlpha(0.5f), Color(1, 0, 0, 0.5f), 1e-6);
    NearColor(Color::Lerp(Color::Black(), Color::White(), 0.5f), Color(0.5f, 0.5f, 0.5f, 1), 1e-6);
    NearColor(Color::Lerp(Color::Red(), Color::Blue(), 1.0f), Color::Blue(), 1e-6);
    NearColor(Color::White(), Color(1, 1, 1, 1), 1e-9);
    NearColor(Color::Black(), Color(0, 0, 0, 1), 1e-9);
    NearColor(Color::Gray(), Color(0.5f, 0.5f, 0.5f, 1), 1e-6);
    NearColor(Color::Transparent(), Color(0, 0, 0, 0), 1e-9);

    // ---------- implicit Vec4 ----------
    { Fire2D::Math::Vec4 v = Color(0.1f, 0.2f, 0.3f, 0.4f);
      CHECK_NEAR(v.x, 0.1, 1e-6); CHECK_NEAR(v.y, 0.2, 1e-6);
      CHECK_NEAR(v.z, 0.3, 1e-6); CHECK_NEAR(v.w, 0.4, 1e-6); }

    // ---------- sRGB <-> linear (alpha never converted) ----------
    CHECK_NEAR(Fire2D::SrgbToLinear(0.0f), 0.0, 1e-6);
    CHECK_NEAR(Fire2D::SrgbToLinear(1.0f), 1.0, 1e-5);
    CHECK_NEAR(Fire2D::SrgbToLinear(0.5f), 0.21404, 1e-4);   // mid sRGB -> darker
    CHECK_NEAR(Fire2D::LinearToSrgb(0.5f), 0.73536, 1e-4);   // mid linear -> brighter
    CHECK_NEAR(Fire2D::LinearToSrgb(0.0f), 0.0, 1e-6);
    CHECK_NEAR(Fire2D::LinearToSrgb(1.0f), 1.0, 1e-5);
    // Round-trip.
    for (float x : { 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        CHECK_NEAR(Fire2D::LinearToSrgb(Fire2D::SrgbToLinear(x)), x, 1e-3);
    // Color overload: rgb converted, alpha bit-exact.
    { Color c = Fire2D::SrgbToLinear(Color(0.5f, 0.5f, 0.5f, 0.3f));
      CHECK_NEAR(c.r, 0.21404, 1e-4); CHECK(c.a == 0.3f); }

    // ---------- ColorPipeline::ToRender (global toggle: save/restore) ----------
    const bool prev = ColorPipeline::LinearEnabled();
    CHECK(prev == false);                                    // default OFF
    NearColor(ColorPipeline::ToRender(Color(0.5f, 0.5f, 0.5f, 0.7f)),
              Color(0.5f, 0.5f, 0.5f, 0.7f), 1e-9);          // identity when OFF

    ColorPipeline::SetLinearEnabled(true);
    CHECK(ColorPipeline::LinearEnabled());
    { Color c = ColorPipeline::ToRender(Color(0.5f, 0.5f, 0.5f, 0.7f));
      CHECK_NEAR(c.r, 0.21404, 1e-4); CHECK(c.a == 0.7f); } // rgb linearized, alpha kept
    NearColor(ColorPipeline::ToRender(Color::Black()), Color::Black(), 1e-6);

    ColorPipeline::SetLinearEnabled(prev);                   // restore global
    CHECK(ColorPipeline::LinearEnabled() == prev);
}
