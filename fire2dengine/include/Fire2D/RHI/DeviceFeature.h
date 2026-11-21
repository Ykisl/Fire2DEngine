#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::RHI {

// Возможности устройства рендера: IRenderDevice::IsFeatureSupported(feature).
// Отвечает бэкенд по живому устройству (драйвер, видеокарта), не по платформе.
// Лимиты (MaxTextureSize, MaxAnisotropy), запросы с параметром
// (SupportsTextureFormat, SupportsShaderFormat) и соглашения бэкенда (Origin,
// ClipSpaceDepthZeroToOne) - отдельными методами IRenderDevice.
enum class DeviceFeature : uint8_t {
    Instancing,                // DrawIndexedInstanced: N копий меша за вызов
    MultisampleRenderTargets,  // RenderTargetDesc::sampleCount > 1 (MSAA)
    DepthTexture,              // RenderTargetDesc::depthAsTexture - глубина как текстура
    SharedDepthStencil,        // CreateRenderTargetSharingDepthStencil (маска post-fx)
    ColorRenderableFloat,      // рисование в RGBA16F / RGBA32F render target
    SrgbBackbuffer,            // backbuffer сам кодирует linear -> sRGB при записи
    AnisotropicFiltering,      // MaxAnisotropy() > 1
    RandomWriteTextures,       // TextureDesc / RenderTargetDesc::randomWrite (RWTexture2D)
    StorageBuffers,            // BufferUsage::Storage читается шейдерами
    RayTracing,                // ускоряющие структуры, конвейер трассировки, DispatchRays (DXR 1.0)
    RayQuery,                  // трассировка внутри шейдера (RayQuery, DXR 1.1)
    AccuratePresentTime,       // GetTime() - время по развёртке дисплея, а не часы CPU
    GpuTimestamps,             // BeginGpuTimer/EndGpuTimer - время отрезков кадра на GPU
    Count
};

// "RayTracing", "ColorRenderableFloat", ... - для логов и диагностики; вне
// диапазона - "Unknown".
FIRE2D_EXPORT const char* DeviceFeatureName(DeviceFeature feature);

} // namespace Fire2D::RHI
