// HDR на живом устройстве: проход вывода кадра (LinearPresent + Graphics::
// ApplyFinalGrading) сверяется с CPU-эталоном Graphics::GradeColor для каждого
// тонмаппера, BloomRenderer даёт ореол вокруг яркого квадрата.
//
// HDR-источник - RGBA16F, очищенный цветом ярче 1 (float-цель clear не
// обрезает); результат - RGBA8 после sRGB OETF, как на экране.

#include "TestHarness.h"

#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/PostProcess/Bloom.h>
#include <Fire2D/Graphics/PostProcess/BloomRenderer.h>
#include <Fire2D/Graphics/PostProcess/ColorAdjustments.h>
#include <Fire2D/Graphics/PostProcess/ColorGrading.h>
#include <Fire2D/Graphics/PostProcess/Tonemapping.h>
#include <Fire2D/Graphics/Volume/VolumeProfile.h>
#include <Fire2D/Graphics/Volume/VolumeStack.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Graphics;

namespace {

std::shared_ptr<RenderTexture> Target(uint32_t w, uint32_t h, RHI::PixelFormat f) {
    RenderTextureOptions o;
    o.colorFormat = f;
    o.filter      = RHI::TextureFilter::Linear;
    return RenderTexture::Create(w, h, o);
}

std::array<int, 3> Read(RHI::IRenderDevice* d, RenderTexture& rt, int x, int y) {
    d->BindRenderTarget(rt.Handle());
    uint8_t p[4] = { 0, 0, 0, 0 };
    d->ReadPixelsRGBA8(uint32_t(x), uint32_t(y), 1, 1, p);
    return { p[0], p[1], p[2] };
}

// Обработка кадра: профиль override'ов -> стек объёмов, как у камеры.
struct Grading {
    VolumeProfile     profile;
    VolumeStack       stack;
    ColorAdjustments& adj   = profile.Add<ColorAdjustments>();
    Tonemapping&      tone  = profile.Add<Tonemapping>();
    Bloom&            bloom = profile.Add<Bloom>();

    const VolumeStack& Stack() {
        stack.Reset();
        stack.Apply(profile, 1.0f);
        return stack;
    }
};

int Expected(float linear) {
    return int(std::lround(std::clamp(LinearToSrgb(std::clamp(linear, 0.0f, 1.0f)), 0.0f, 1.0f) * 255.0f));
}

} // namespace

void RunHdrTests(RHI::IRenderDevice* device) {
    Test::Suite suite("HDR");
    if (!device) return;
    if (!device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        CHECK_MSG(true, "no float render targets - HDR checks skipped");
        return;
    }
    auto present = std::make_shared<Material>(BuiltinShaders::LinearPresent());
    auto hdr = Target(4, 4, RHI::PixelFormat::RGBA16F);
    auto out = Target(4, 4, RHI::PixelFormat::RGBA8);
    CHECK(present && hdr && out);
    if (!present || !hdr || !out) return;

    const Math::Vec3 scene{ 4.0f, 1.0f, 0.2f };   // ярче 1 по красному
    device->BindRenderTarget(hdr->Handle());
    device->SetClearColor(Color{ scene.x, scene.y, scene.z, 1.0f });
    device->Clear(RHI::ClearFlag_Color);

    // ---------- Проход вывода = CPU-эталон, для всех тонмапперов ----------
    auto check = [&](Grading& g, const char* what) {
        const VolumeStack& v = g.Stack();
        ApplyFinalGrading(*present, &v, nullptr);
        present->SetFloat("_ApplyOETF", 1.0f);
        Blit(hdr->AsTexture(), *out, *present);
        const auto px = Read(device, *out, 1, 1);
        const Math::Vec3 ref = GradeColor(v, scene);
        const bool ok = std::abs(px[0] - Expected(ref.x)) <= 2 && std::abs(px[1] - Expected(ref.y)) <= 2
                     && std::abs(px[2] - Expected(ref.z)) <= 2;
        CHECK_MSG(ok, what);
        if (!ok) std::printf("      got %d %d %d, want %d %d %d\n", px[0], px[1], px[2],
                             Expected(ref.x), Expected(ref.y), Expected(ref.z));
    };
    Grading p;
    p.adj.postExposure.Override(-0.5f);                          // включает обработку
    check(p, "no tonemapper: clipped like before");
    p.tone.mode.Override(TonemappingMode::Neutral); check(p, "Neutral matches the CPU reference");
    p.tone.mode.Override(TonemappingMode::ACES);    check(p, "ACES matches the CPU reference");
    p.tone.mode.Override(TonemappingMode::AgX);     check(p, "AgX matches the CPU reference");
    p.adj.saturation.Override(-40.0f);
    p.adj.contrast.Override(25.0f);
    p.adj.colorFilter.Override(HDRColor(Color{ 1.0f, 0.8f, 0.6f, 1.0f }, 0.5f));
    check(p, "exposure + filter + contrast + saturation + AgX match");

    // Обработка выключена - копия бит в бит (Graphics::Blit по-прежнему копирует).
    ApplyFinalGrading(*present, nullptr, nullptr);
    present->SetFloat("_ApplyOETF", 0.0f);
    {
        auto ldr = Target(4, 4, RHI::PixelFormat::RGBA8);
        device->BindRenderTarget(ldr->Handle());
        device->SetClearColor(Color{ 0.25f, 0.5f, 0.75f, 1.0f });
        device->Clear(RHI::ClearFlag_Color);
        Blit(ldr->AsTexture(), *out, *present);
        const auto px = Read(device, *out, 2, 2);
        CHECK_MSG(std::abs(px[0] - 64) <= 1 && std::abs(px[1] - 128) <= 1 && std::abs(px[2] - 191) <= 1,
                  "grading off: present is a plain copy");
    }

    // ---------- Bloom: ореол вокруг яркого квадрата ----------
    {
        constexpr int N = 64;
        std::vector<uint8_t> px(size_t(N * N * 4), 0);
        for (int y = 28; y < 36; ++y)
            for (int x = 28; x < 36; ++x)
                for (int c = 0; c < 4; ++c) px[size_t((y * N + x) * 4 + c)] = 255;
        TextureOptions to;
        to.minFilter = to.magFilter = RHI::TextureFilter::Nearest;
        auto square = Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, to);
        auto bright = Target(N, N, RHI::PixelFormat::RGBA16F);
        auto shown  = Target(N, N, RHI::PixelFormat::RGBA8);
        CHECK(square && bright && shown);
        if (square && bright && shown) {
            // Квадрат яркости 16 (+4 EV) в HDR-цель.
            Grading boost;
            boost.adj.postExposure.Override(4.0f);
            ApplyFinalGrading(*present, &boost.Stack(), nullptr);
            present->SetFloat("_ApplyOETF", 0.0f);
            Blit(square, *bright, *present);

            BloomRenderer bloom;
            Grading p2;
            p2.bloom.intensity.Override(1.0f);
            p2.bloom.threshold.Override(1.0f);
            auto halo = bloom.Render(bright->AsTexture(), N, N, p2.bloom.Settings());
            CHECK_MSG(halo != nullptr, "bloom texture produced");

            auto shot = [&](const std::shared_ptr<Texture>& b) {
                ApplyFinalGrading(*present, &p2.Stack(), b);
                present->SetFloat("_ApplyOETF", 1.0f);
                Blit(bright->AsTexture(), *shown, *present);
                return Read(device, *shown, 32 + 10, 32);   // 6 пикселей правее квадрата
            };
            const auto lit  = shot(halo);
            const auto dark = shot(nullptr);
            CHECK_MSG(lit[0] > 20, "bloom lights up pixels outside the bright square");
            CHECK_MSG(dark[0] == 0, "without bloom the pixel stays black");
            shot(halo);
            const auto corner = Read(device, *shown, 2, 2);
            CHECK_MSG(corner[0] < lit[0], "halo falls off with distance");

            p2.bloom.intensity.Override(0.0f);
            CHECK_MSG(bloom.Render(bright->AsTexture(), N, N, p2.bloom.Settings()) == nullptr, "intensity 0 - bloom off");
            bloom.Invalidate();
        }
    }
    device->BindRenderTarget(nullptr);
}
