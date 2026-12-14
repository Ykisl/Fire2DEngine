#pragma once

#include "Fire2D/Platform/Window.h"

#include <memory>

namespace Fire2D::Platform {

class IWindowBackend {
public:
    virtual ~IWindowBackend() = default;

    virtual bool IsValid() const = 0;
    virtual Window::GLContextApi ContextApi() const = 0;
    virtual void* NativeWindowHandle() const = 0;
    virtual void* PlatformWindowHandle() const { return nullptr; }
    virtual RHI::ProcLoaderFn GLProcLoader() const = 0;

    virtual void SwapBuffers() = 0;
    virtual bool PollEvents() = 0;

    virtual uint32_t Width() const = 0;
    virtual uint32_t Height() const = 0;
    virtual bool IsFullscreen() const = 0;
    virtual VsyncMode GetVsyncMode() const = 0;
    virtual double RefreshRate() const = 0;
    virtual bool IsFocused() const = 0;
    virtual bool IsMinimized() const = 0;
    virtual bool IsVisible() const = 0;
    virtual double LastSwapSeconds() const = 0;
    virtual GraphicsOutputFeatures GetGraphicsOutputFeatures() const = 0;

    virtual void Show() = 0;
    virtual void SetSize(uint32_t width, uint32_t height) = 0;
    virtual void SetFullscreen(bool fullscreen) = 0;
    virtual void SetVsyncMode(VsyncMode mode) = 0;
    virtual void SetTitle(const std::string& title) = 0;
    virtual void SetResizeCallback(Window::ResizeCallback callback) = 0;
    virtual void SetLifecycleCallback(Window::LifecycleCallback) {}
};

std::unique_ptr<IWindowBackend> CreateWindowBackend(const WindowDesc& desc,
                                                     WindowSurface surface);

} // namespace Fire2D::Platform
