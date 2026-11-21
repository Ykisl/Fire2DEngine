// Post-fx occluder mask: OccluderStencil state-константы (bit-семантика - самая
// error-prone часть), excludeFromPostFx-дефолты, PostProcessContext::mask()
// дефолт + PostProcessStack::Execute mask-параметр (passthrough/camera-guard
// ветки, GL-free). Пиксельный резолв (shared-RB FBO, stencil->R8) и
// SpriteBatch flush-key проверяются визуально в WaterDemo (M-key A/B) - им
// нужен GL-контекст, недоступный в headless.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/Volume/VolumeStack.h>

#include <Fire2D/Graphics/OccluderStencil.h>
#include <Fire2D/Graphics/Sprite.h>
#include <Fire2D/Graphics/PostProcess/PostProcessContext.h>
#include <Fire2D/Graphics/PostProcess/PostProcessStack.h>
#include <Fire2D/Graphics/PostProcess/PostEffect.h>
#include <Fire2D/Scene/SpriteRenderer.h>

using namespace Fire2D;

namespace {

struct DummyEffect : Graphics::PostEffect {
    void Render(Graphics::PostProcessContext&) override {}
};

} // namespace

void RunPostFxMaskTests() {
    Test::Suite s("PostFxMask");

    // ---------- OccluderStencil: bit-семантика ----------
    CHECK(Graphics::kPostFxOccluderBit == 0x01);

    {
        const RHI::StencilState& w = Graphics::OccluderStencilWrite();
        CHECK(w.enabled);
        CHECK(w.writeMask == Graphics::kPostFxOccluderBit);  // пишем РОВНО occluder-бит
        CHECK(w.readMask == 0xFF);                            // compare=Always - read-маска не ограничена
        CHECK(w.reference == 1);
        CHECK(w.front.compare     == RHI::CompareOp::Always);
        CHECK(w.front.passOp      == RHI::StencilOp::Replace);
        CHECK(w.front.depthFailOp == RHI::StencilOp::Replace); // depth-rejected всё равно метит
        CHECK(w.front.failOp      == RHI::StencilOp::Keep);
        // back == front (2D - одинаковые операции для обеих граней).
        CHECK(w.back.compare     == w.front.compare);
        CHECK(w.back.passOp      == w.front.passOp);
        CHECK(w.back.depthFailOp == w.front.depthFailOp);
    }

    {
        const RHI::StencilState& t = Graphics::OccluderStencilTest();
        CHECK(t.enabled);
        CHECK(t.readMask  == Graphics::kPostFxOccluderBit);  // тестируем РОВНО occluder-бит
        CHECK(t.writeMask == 0);                              // резолв не пишет stencil
        CHECK(t.reference == 1);
        CHECK(t.front.compare     == RHI::CompareOp::Equal);
        CHECK(t.front.passOp      == RHI::StencilOp::Keep);
        CHECK(t.front.failOp      == RHI::StencilOp::Keep);
        CHECK(t.front.depthFailOp == RHI::StencilOp::Keep);
        CHECK(t.back.compare      == t.front.compare);
    }

    {
        const RHI::StencilState& d = Graphics::StencilDisabled();
        CHECK(!d.enabled);
    }

    // Write/Test согласованы: write ставит ровно тот бит, ref, что test читает.
    {
        const RHI::StencilState& w = Graphics::OccluderStencilWrite();
        const RHI::StencilState& t = Graphics::OccluderStencilTest();
        CHECK(w.reference == t.reference);                     // оба ref=1
        CHECK(w.writeMask == t.readMask);                     // write пишет бит, test его читает
        CHECK((w.writeMask & t.readMask) == Graphics::kPostFxOccluderBit);
    }

    // Function-local-static идентичность стабильна между вызовами (не пересоздаётся).
    CHECK(&Graphics::OccluderStencilWrite() == &Graphics::OccluderStencilWrite());

    // ---------- excludeFromPostFx дефолты ----------
    {
        Graphics::Sprite sp;
        CHECK(!sp.excludeFromPostFx);                         // дефолт false (opt-in)
        CHECK(!sp.occluderAlphaTest);                         // дефолт false (whole-quad)
        sp.excludeFromPostFx = true;
        CHECK(sp.excludeFromPostFx);
    }
    {
        SpriteRenderer sr;
        CHECK(!sr.excludeFromPostFx);                         // дефолт false
        CHECK(!sr.occluderAlphaTest);                         // дефолт false (whole-quad, backward-compat)
    }

    // ---------- PostProcessContext::mask() дефолт ----------
    // Свежий контекст: mask()==nullptr (graceful-degradation - эффект везде).
    {
        Graphics::PostProcessContext ctx;
        CHECK(ctx.mask() == nullptr);
    }

    // ---------- PostProcessStack::Execute mask-параметр (GL-free ветки) ----------
    {
        Graphics::PostProcessStack stack;
        const Graphics::VolumeStack volumes;

        // Пустой стек: passthrough ДО любого device/camera-доступа. mask
        // игнорируется, цвет-пространство сохраняется.
        auto r1 = stack.Execute(nullptr, 64, 64, RHI::PixelFormat::RGBA8,
                                /*sceneIsLinear=*/true, volumes, /*maskTex=*/nullptr);
        CHECK(r1.texture == nullptr);                         // passthrough от sceneTex=nullptr
        CHECK(r1.isLinear == true);

        auto r2 = stack.Execute(nullptr, 64, 64, RHI::PixelFormat::RGBA8,
                                /*sceneIsLinear=*/false, volumes);   // дефолтный mask-аргумент
        CHECK(r2.isLinear == false);

        // Активный эффект, но без MainCamera (headless): camera-guard → passthrough,
        // эффект НЕ запускается, mask-параметр сосуществует без краша.
        auto eff = std::make_shared<DummyEffect>();
        stack.Add(eff);
        CHECK(stack.HasActiveEffects(volumes));
        auto r3 = stack.Execute(nullptr, 64, 64, RHI::PixelFormat::RGBA8,
                                /*sceneIsLinear=*/true, volumes, /*maskTex=*/nullptr);
        CHECK(r3.texture == nullptr);
        CHECK(r3.isLinear == true);
    }
}
