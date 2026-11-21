// IRenderDevice::IsFeatureSupported на живом устройстве: ответ совпадает с
// поведением (заявлено - ресурс создаётся и работает; трассировки нет - её
// объекты не создаются), зависимые возможности согласованы, Graphics::
// IsFeatureSupported отвечает за текущее устройство.

#include "TestHarness.h"

#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace Fire2D;
using RHI::DeviceFeature;

void RunDeviceFeatureTests(RHI::IRenderDevice* device) {
    Test::Suite suite("DeviceFeatures");
    auto has = [&](DeviceFeature f) { return device->IsFeatureSupported(f); };

    std::string list;
    bool sameAsGraphics = true;
    for (uint8_t i = 0; i < uint8_t(DeviceFeature::Count); ++i) {
        const auto f = DeviceFeature(i);
        if (Graphics::IsFeatureSupported(f) != has(f)) sameAsGraphics = false;
        if (has(f)) list += std::string(list.empty() ? "" : ", ") + RHI::DeviceFeatureName(f);
    }
    std::printf("  [DeviceFeatures] %s\n", list.empty() ? "none" : list.c_str());
    CHECK_MSG(sameAsGraphics, "Graphics::IsFeatureSupported must answer for the current device");
    CHECK(!has(DeviceFeature::Count));

    // Согласованность: RayQuery - часть DXR 1.1; конвейер трассировки пишет в
    // RWTexture2D и читает данные сцены из storage-буферов.
    CHECK(!has(DeviceFeature::RayQuery) || has(DeviceFeature::RayTracing));
    CHECK(!has(DeviceFeature::RayTracing) ||
          (has(DeviceFeature::RandomWriteTextures) && has(DeviceFeature::StorageBuffers)));
    CHECK(has(DeviceFeature::AnisotropicFiltering) == (device->MaxAnisotropy() > 1.0f));

    // Заявлено - работает.
    if (has(DeviceFeature::ColorRenderableFloat)) {
        RHI::RenderTargetDesc d; d.width = d.height = 4; d.colorFormat = RHI::PixelFormat::RGBA16F;
        CHECK_MSG(device->CreateRenderTarget(d) != nullptr, "ColorRenderableFloat: RGBA16F target must be created");
    }
    if (has(DeviceFeature::MultisampleRenderTargets)) {
        RHI::RenderTargetDesc d; d.width = d.height = 4; d.sampleCount = 4;
        auto rt = device->CreateRenderTarget(d);
        CHECK_MSG(rt && rt->SampleCount() > 1, "MultisampleRenderTargets: MSAA target must be multisampled");
    }
    if (has(DeviceFeature::DepthTexture)) {
        RHI::RenderTargetDesc d; d.width = d.height = 4; d.hasDepth = d.hasStencil = d.depthAsTexture = true;
        auto rt = device->CreateRenderTarget(d);
        CHECK_MSG(rt && rt->DepthTexture(), "DepthTexture: depthAsTexture target must expose its depth");
    }
    if (has(DeviceFeature::SharedDepthStencil)) {
        RHI::RenderTargetDesc d; d.width = d.height = 4; d.hasDepth = d.hasStencil = true;
        auto source = device->CreateRenderTarget(d);
        RHI::RenderTargetDesc mask; mask.width = mask.height = 4; mask.colorFormat = RHI::PixelFormat::R8;
        CHECK_MSG(source && device->CreateRenderTargetSharingDepthStencil(mask, source.get()),
                  "SharedDepthStencil: a target sharing depth/stencil must be created");
    }
    if (has(DeviceFeature::RandomWriteTextures)) {
        RHI::TextureDesc d; d.width = d.height = 4; d.format = RHI::PixelFormat::RGBA16F; d.randomWrite = true;
        CHECK_MSG(device->CreateTexture(d) != nullptr, "RandomWriteTextures: randomWrite texture must be created");
    }
    if (has(DeviceFeature::StorageBuffers)) {
        RHI::BufferDesc d; d.usage = RHI::BufferUsage::Storage; d.size = 64; d.stride = 16;
        CHECK_MSG(device->CreateBuffer(d) != nullptr, "StorageBuffers: storage buffer must be created");
    }

    // Трассировка: объекты создаются ровно тогда, когда она заявлена.
    RHI::TopLevelASDesc tlas;
    const bool created = device->CreateTopLevelAS(tlas) != nullptr;
    CHECK_MSG(created == has(DeviceFeature::RayTracing), "CreateTopLevelAS must follow DeviceFeature::RayTracing");

    // Время на GPU: вложенные отрезки вокруг работы, время готового кадра
    // приходит через кадр-два (D3D12 - после Present, GL - когда GPU выполнил).
    std::vector<RHI::GpuTiming> timings;
    if (has(DeviceFeature::GpuTimestamps)) {
        bool got = false;
        for (int frame = 0; frame < 200 && !got; ++frame) {
            device->BeginGpuTimer("Outer");
            device->BeginGpuTimer("Inner");
            device->SetClearColor(Color::Black());
            device->Clear(RHI::ClearFlag_Color);
            device->EndGpuTimer();
            device->EndGpuTimer();
            if (device->OwnsSwapchain()) device->Present(false);
            got = device->ReadGpuTimings(timings);
            if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(2));   // GPU догоняет
        }
        CHECK_MSG(got, "GpuTimestamps: timings of a finished frame arrive");
        if (got) {
            const bool shape = timings.size() == 2 && timings[0].name == "Outer" && timings[0].depth == 0 &&
                               timings[1].name == "Inner" && timings[1].depth == 1;
            CHECK_MSG(shape, "GpuTimestamps: scopes keep order, names and nesting");
            if (shape)
                CHECK_MSG(timings[0].milliseconds >= timings[1].milliseconds && timings[1].milliseconds >= 0.0,
                          "GpuTimestamps: the outer scope contains the inner one");
        }
    } else {
        device->BeginGpuTimer("Unsupported");
        device->EndGpuTimer();
        CHECK_MSG(!device->ReadGpuTimings(timings), "without GpuTimestamps the timers are no-ops");
    }
}
