#pragma once

#include "Fire2D/RHI/GraphicsAPI.h"

#include <cstdint>

namespace Fire2D::RHI {

// Параметры IRenderDevice::Initialize. Каждый бэкенд берёт своё:
//   OpenGL ES  - glProcLoader текущего GL-контекста окна;
//   Direct3D 12 - nativeWindow (HWND окна без GL-контекста) + размер backbuffer'а.
struct DeviceInitInfo {
    ProcLoaderFn glProcLoader = nullptr;
    void*        nativeWindow = nullptr;
    uint32_t     width        = 0;
    uint32_t     height       = 0;
    bool         debugLayer   = false;   // D3D12: debug layer (FIRE2D_D3D12_DEBUG=1)
};

} // namespace Fire2D::RHI
