#include "Fire2D/RHI/DeviceFeature.h"

namespace Fire2D::RHI {

const char* DeviceFeatureName(DeviceFeature feature) {
    switch (feature) {
        case DeviceFeature::Instancing:               return "Instancing";
        case DeviceFeature::MultisampleRenderTargets: return "MultisampleRenderTargets";
        case DeviceFeature::DepthTexture:             return "DepthTexture";
        case DeviceFeature::SharedDepthStencil:       return "SharedDepthStencil";
        case DeviceFeature::ColorRenderableFloat:     return "ColorRenderableFloat";
        case DeviceFeature::SrgbBackbuffer:           return "SrgbBackbuffer";
        case DeviceFeature::AnisotropicFiltering:     return "AnisotropicFiltering";
        case DeviceFeature::RandomWriteTextures:      return "RandomWriteTextures";
        case DeviceFeature::StorageBuffers:           return "StorageBuffers";
        case DeviceFeature::RayTracing:               return "RayTracing";
        case DeviceFeature::RayQuery:                 return "RayQuery";
        case DeviceFeature::AccuratePresentTime:      return "AccuratePresentTime";
        case DeviceFeature::GpuTimestamps:            return "GpuTimestamps";
        case DeviceFeature::Count:                    break;
    }
    return "Unknown";
}

} // namespace Fire2D::RHI
