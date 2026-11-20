// RHI::CreateDevice: устройство выбранного бэкенда. Какие бэкенды собраны,
// решает FIRE2D_RHI_BACKENDS (cmake/Fire2DRenderBackends.cmake).

#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::RHI {

std::unique_ptr<IRenderDevice> CreateGLES3Device();
#if defined(FIRE2D_HAS_D3D12)
std::unique_ptr<IRenderDevice> CreateD3D12Device();
#endif

std::unique_ptr<IRenderDevice> CreateDevice(GraphicsAPI api) {
    switch (api) {
        case GraphicsAPI::OpenGLES3:  return CreateGLES3Device();
#if defined(FIRE2D_HAS_D3D12)
        case GraphicsAPI::Direct3D12: return CreateD3D12Device();
#endif
        default:                      return nullptr;
    }
}

} // namespace Fire2D::RHI
