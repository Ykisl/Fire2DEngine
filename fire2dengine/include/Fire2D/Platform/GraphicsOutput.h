#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Core/ApplicationEvent.h"
#include "Fire2D/RHI/GraphicsAPI.h"

#include <cstdint>
#include <functional>
#include <string>

namespace Fire2D {

// Hardware - present синхронизируется драйвером; Software - кадр пейсит
// Application по wall-clock; Off - свободный цикл без синхронизации.
enum class VsyncMode { Off, Hardware, Software };

// Возможности конкретного вывода, а не видеокарты (для возможностей устройства
// есть отдельный RHI::DeviceFeature). WindowEvents означает, что вывод также
// реализует IWindowGraphicsOutput.
enum class GraphicsOutputFeature : uint8_t {
    WindowEvents,
    WindowManagement,
    Resizing,
    Fullscreen,
    VSync,
    DisplayRefreshRate,
    OpenGLESContext,
    NativeWindow,
    Count
};

using GraphicsOutputFeatures = uint32_t;

constexpr GraphicsOutputFeatures GraphicsOutputFeatureBit(GraphicsOutputFeature feature) {
    return GraphicsOutputFeatures{1} << static_cast<uint8_t>(feature);
}

class FIRE2D_EXPORT IGraphicsOutput {
public:
    virtual ~IGraphicsOutput() = default;

    virtual bool IsValid() const = 0;
    virtual uint32_t Width() const = 0;
    virtual uint32_t Height() const = 0;
    float Aspect() const {
        const uint32_t height = Height();
        return height > 0 ? (float)Width() / (float)height : 1.0f;
    }

    virtual void SwapBuffers() = 0;
    virtual void* NativeWindowHandle() const = 0;
    // Handle оконного toolkit'а (GLFWwindow* у GLFW backend), если host'у нужны
    // platform-specific callbacks. Отличается от OS handle (HWND/ANativeWindow).
    virtual void* PlatformWindowHandle() const { return nullptr; }
    virtual RHI::ProcLoaderFn GLProcLoader() const = 0;
    virtual double RefreshRate() const = 0;
    virtual double LastSwapSeconds() const = 0;

    virtual GraphicsOutputFeatures GetGraphicsOutputFeatures() const = 0;
    bool IsGraphicsOutputFeatureSupported(GraphicsOutputFeature feature) const {
        return feature >= GraphicsOutputFeature::WindowEvents &&
               feature < GraphicsOutputFeature::Count &&
               (GetGraphicsOutputFeatures() & GraphicsOutputFeatureBit(feature)) != 0;
    }
    bool HasGLContext() const {
        return IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::OpenGLESContext);
    }
};

class FIRE2D_EXPORT IWindowGraphicsOutput : public IGraphicsOutput {
public:
    using ResizeCallback = std::function<void(uint32_t width, uint32_t height)>;
    // Вызывается синхронно из PollEvents, в том числе пока кадры остановлены.
    // false прерывает ожидание (приложение завершает работу).
    using LifecycleCallback = std::function<bool(ApplicationEvent)>;
    virtual void SetLifecycleCallback(LifecycleCallback) {}

    virtual bool PollEvents() = 0;
    virtual bool IsFullscreen() const = 0;
    virtual bool IsVSync() const = 0;
    virtual VsyncMode GetVsyncMode() const = 0;
    virtual bool IsFocused() const = 0;
    virtual bool IsMinimized() const = 0;
    virtual bool IsVisible() const = 0;

    virtual void Show() = 0;
    virtual void SetSize(uint32_t width, uint32_t height) = 0;
    virtual void SetFullscreen(bool fullscreen) = 0;
    virtual void SetVSync(bool vsync) = 0;
    virtual void SetVsyncMode(VsyncMode mode) = 0;
    virtual void SetTitle(const std::string& title) = 0;
    virtual void SetResizeCallback(ResizeCallback callback) = 0;
};

} // namespace Fire2D
