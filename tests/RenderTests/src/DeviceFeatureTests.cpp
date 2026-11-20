// IRenderDevice::IsFeatureSupported на живом устройстве: ответ совпадает с
// поведением (заявлено - ресурс создаётся и работает; трассировки нет - её
// объекты не создаются), зависимые возможности согласованы, Graphics::
// IsFeatureSupported отвечает за текущее устройство.

#include "TestHarness.h"

#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <cstdio>
#include <string>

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
}
