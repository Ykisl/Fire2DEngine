#pragma once

#include "Fire2D/Platform/Window.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <memory>

namespace Fire2D::detail {

// Порядок полей гарантирует разрушение устройства до окна.
struct GraphicsRuntime {
    std::unique_ptr<IGraphicsOutput> output;
    std::unique_ptr<RHI::IRenderDevice> device;
};

GraphicsRuntime CreateGraphicsRuntime(const WindowDesc& desc);

} // namespace Fire2D::detail
