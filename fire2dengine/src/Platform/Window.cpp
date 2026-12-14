#include "WindowBackend.h"

namespace Fire2D {

Window::Window(const WindowDesc& desc, WindowSurface surface)
    : m_Backend(Platform::CreateWindowBackend(desc, surface)) {}

Window::~Window() = default;

const char* Window::ContextApiName(GLContextApi api) {
    switch (api) {
        case GLContextApi::Native: return "native";
        case GLContextApi::EGL:    return "angle";
        case GLContextApi::None:   return "none";
    }
    return "none";
}

bool Window::IsValid() const {
    return m_Backend && m_Backend->IsValid();
}

Window::GLContextApi Window::ContextApi() const {
    return m_Backend ? m_Backend->ContextApi() : GLContextApi::None;
}

GraphicsOutputFeatures Window::GetGraphicsOutputFeatures() const {
    return m_Backend ? m_Backend->GetGraphicsOutputFeatures() : 0;
}

void* Window::NativeWindowHandle() const {
    return m_Backend ? m_Backend->NativeWindowHandle() : nullptr;
}

void* Window::PlatformWindowHandle() const {
    return m_Backend ? m_Backend->PlatformWindowHandle() : nullptr;
}

RHI::ProcLoaderFn Window::GLProcLoader() const {
    return m_Backend ? m_Backend->GLProcLoader() : nullptr;
}

void Window::SwapBuffers() {
    if (m_Backend) m_Backend->SwapBuffers();
}

bool Window::PollEvents() {
    return m_Backend && m_Backend->PollEvents();
}

uint32_t Window::Width() const {
    return m_Backend ? m_Backend->Width() : 0;
}

uint32_t Window::Height() const {
    return m_Backend ? m_Backend->Height() : 0;
}

bool Window::IsFullscreen() const {
    return m_Backend && m_Backend->IsFullscreen();
}

bool Window::IsVSync() const {
    return GetVsyncMode() != VsyncMode::Off;
}

VsyncMode Window::GetVsyncMode() const {
    return m_Backend ? m_Backend->GetVsyncMode() : VsyncMode::Off;
}

double Window::RefreshRate() const {
    return m_Backend ? m_Backend->RefreshRate() : 0.0;
}

bool Window::IsFocused() const {
    return m_Backend && m_Backend->IsFocused();
}

bool Window::IsMinimized() const {
    return !m_Backend || m_Backend->IsMinimized();
}

bool Window::IsVisible() const {
    return m_Backend && m_Backend->IsVisible();
}

double Window::LastSwapSeconds() const {
    return m_Backend ? m_Backend->LastSwapSeconds() : 0.0;
}

void Window::Show() {
    if (m_Backend) m_Backend->Show();
}

void Window::SetSize(uint32_t width, uint32_t height) {
    if (m_Backend) m_Backend->SetSize(width, height);
}

void Window::SetFullscreen(bool fullscreen) {
    if (m_Backend) m_Backend->SetFullscreen(fullscreen);
}

void Window::SetVSync(bool vsync) {
    SetVsyncMode(vsync ? VsyncMode::Hardware : VsyncMode::Off);
}

void Window::SetVsyncMode(VsyncMode mode) {
    if (m_Backend) m_Backend->SetVsyncMode(mode);
}

void Window::SetTitle(const std::string& title) {
    if (m_Backend) m_Backend->SetTitle(title);
}

void Window::SetResizeCallback(ResizeCallback callback) {
    if (m_Backend) m_Backend->SetResizeCallback(std::move(callback));
}

void Window::SetLifecycleCallback(LifecycleCallback callback) {
    if (m_Backend) m_Backend->SetLifecycleCallback(std::move(callback));
}

} // namespace Fire2D
