#include "../WindowBackend.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/Platform/Android.h"

#include <android/input.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>

#include <chrono>

namespace Fire2D::Platform {

namespace {
android_app* g_AndroidApp = nullptr;
}

void SetAndroidApp(android_app* app) { g_AndroidApp = app; }
android_app* GetAndroidApp() { return g_AndroidApp; }
float GetAndroidDensityScale() {
    if (!g_AndroidApp || !g_AndroidApp->config) return 1.0f;
    const int density = AConfiguration_getDensity(g_AndroidApp->config);
    return density > 0 ? (float)density / 160.0f : 1.0f;
}

namespace {

class AndroidWindowBackend final : public IWindowBackend {
public:
    AndroidWindowBackend(const WindowDesc& desc, WindowSurface surface);
    ~AndroidWindowBackend() override;

    bool IsValid() const override {
        return !m_Failed && m_Context != EGL_NO_CONTEXT && m_Surface != EGL_NO_SURFACE;
    }
    Window::GLContextApi ContextApi() const override {
        return m_Context != EGL_NO_CONTEXT ? Window::GLContextApi::EGL : Window::GLContextApi::None;
    }
    void* NativeWindowHandle() const override {
        return m_App ? m_App->window : nullptr;
    }
    RHI::ProcLoaderFn GLProcLoader() const override {
        return reinterpret_cast<RHI::ProcLoaderFn>(&eglGetProcAddress);
    }

    void SwapBuffers() override;
    bool PollEvents() override;

    uint32_t Width() const override { return m_Width; }
    uint32_t Height() const override { return m_Height; }
    bool IsFullscreen() const override { return true; }
    VsyncMode GetVsyncMode() const override { return m_VsyncMode; }
    double RefreshRate() const override { return 0.0; }
    bool IsFocused() const override { return m_Focused; }
    bool IsMinimized() const override { return m_Minimized || m_Surface == EGL_NO_SURFACE; }
    bool IsVisible() const override { return !m_Minimized && m_Surface != EGL_NO_SURFACE; }
    double LastSwapSeconds() const override { return m_LastSwapSec; }
    GraphicsOutputFeatures GetGraphicsOutputFeatures() const override {
        GraphicsOutputFeatures features =
            GraphicsOutputFeatureBit(GraphicsOutputFeature::WindowEvents) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::Resizing) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::Fullscreen) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::VSync) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::OpenGLESContext);
        if (NativeWindowHandle())
            features |= GraphicsOutputFeatureBit(GraphicsOutputFeature::NativeWindow);
        return features;
    }

    void Show() override {}
    void SetSize(uint32_t, uint32_t) override {}
    void SetFullscreen(bool) override {}
    void SetVsyncMode(VsyncMode mode) override {
        m_VsyncMode = mode;
        if (m_Display != EGL_NO_DISPLAY)
            eglSwapInterval(m_Display, mode == VsyncMode::Hardware ? 1 : 0);
    }
    void SetTitle(const std::string&) override {}
    void SetResizeCallback(Window::ResizeCallback callback) override {
        m_OnResize = std::move(callback);
    }
    void SetLifecycleCallback(Window::LifecycleCallback callback) override {
        m_OnLifecycle = std::move(callback);
    }

private:
    void Notify(ApplicationEvent event) {
        if (!m_Destroyed && m_OnLifecycle && !m_OnLifecycle(event))
            m_Destroyed = true;
    }

    void SetSuspended(bool suspended) {
        if (!m_OnLifecycle || m_Suspended == suspended) return;
        m_Suspended = suspended;
        Notify(suspended ? ApplicationEvent::Pause : ApplicationEvent::Resume);
    }

    bool InitializeEGL();
    bool CreateSurface();
    void DestroySurface();
    bool ProcessEvent(bool block);
    void OnAppCmd(int32_t command);
    int32_t OnInputEvent(AInputEvent* event);
    void UpdateSize();

    static void AppCmdCallback(android_app* app, int32_t command) {
        auto* self = static_cast<AndroidWindowBackend*>(app->userData);
        if (self) self->OnAppCmd(command);
    }
    static int32_t InputCallback(android_app* app, AInputEvent* event) {
        auto* self = static_cast<AndroidWindowBackend*>(app->userData);
        return self ? self->OnInputEvent(event) : 0;
    }

    android_app*  m_App = nullptr;
    EGLDisplay    m_Display = EGL_NO_DISPLAY;
    EGLContext    m_Context = EGL_NO_CONTEXT;
    EGLSurface    m_Surface = EGL_NO_SURFACE;
    EGLConfig     m_Config = nullptr;
    uint32_t      m_Width = 0;
    uint32_t      m_Height = 0;
    VsyncMode     m_VsyncMode = VsyncMode::Hardware;
    bool          m_Focused = false;
    bool          m_Minimized = false;
    bool          m_Suspended = false;
    bool          m_Destroyed = false;
    bool          m_Failed = false;
    double        m_LastSwapSec = 0.0;
    Window::ResizeCallback m_OnResize;
    Window::LifecycleCallback m_OnLifecycle;
};

AndroidWindowBackend::AndroidWindowBackend(const WindowDesc& desc, WindowSurface surface)
    : m_App(GetAndroidApp()), m_Width(desc.width), m_Height(desc.height),
      m_VsyncMode(desc.vsync ? desc.vsyncMode : VsyncMode::Off) {
    if (surface != WindowSurface::OpenGLES) {
        FIRE2D_ERROR("Android window backend supports only an OpenGL ES surface");
        m_Failed = true;
        return;
    }
    if (!m_App) {
        FIRE2D_ERROR("Android app is not set; call Platform::SetAndroidApp from android_main");
        m_Failed = true;
        return;
    }
    m_App->userData = this;
    m_App->onAppCmd = &AndroidWindowBackend::AppCmdCallback;
    m_App->onInputEvent = &AndroidWindowBackend::InputCallback;

    if (!InitializeEGL()) {
        m_Failed = true;
        return;
    }
    while (!m_Destroyed && !m_Failed && m_Surface == EGL_NO_SURFACE) {
        ProcessEvent(true);
    }
    if (m_Destroyed) m_Failed = true;
}

AndroidWindowBackend::~AndroidWindowBackend() {
    if (m_App && m_App->userData == this) {
        m_App->onInputEvent = nullptr;
        m_App->onAppCmd = nullptr;
        m_App->userData = nullptr;
    }
    DestroySurface();
    if (m_Display != EGL_NO_DISPLAY) {
        if (m_Context != EGL_NO_CONTEXT) eglDestroyContext(m_Display, m_Context);
        eglTerminate(m_Display);
    }
    m_Context = EGL_NO_CONTEXT;
    m_Display = EGL_NO_DISPLAY;
}

bool AndroidWindowBackend::InitializeEGL() {
    m_Display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (m_Display == EGL_NO_DISPLAY || !eglInitialize(m_Display, nullptr, nullptr)) {
        FIRE2D_ERROR("Android EGL: eglInitialize failed");
        return false;
    }
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        FIRE2D_ERROR("Android EGL: eglBindAPI(GLES) failed");
        return false;
    }

    const EGLint configAttributes[] = {
        EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE,        8,
        EGL_GREEN_SIZE,      8,
        EGL_BLUE_SIZE,       8,
        EGL_ALPHA_SIZE,      8,
        EGL_DEPTH_SIZE,      24,
        EGL_STENCIL_SIZE,    8,
        EGL_NONE
    };
    EGLint configCount = 0;
    if (!eglChooseConfig(m_Display, configAttributes, &m_Config, 1, &configCount) ||
        configCount < 1) {
        FIRE2D_ERROR("Android EGL: no RGBA8/GLES3 window config");
        return false;
    }

    const EGLint contextAttributes[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE
    };
    m_Context = eglCreateContext(m_Display, m_Config, EGL_NO_CONTEXT, contextAttributes);
    if (m_Context == EGL_NO_CONTEXT) {
        FIRE2D_ERROR("Android EGL: GLES3 context creation failed");
        return false;
    }
    return true;
}

bool AndroidWindowBackend::CreateSurface() {
    if (!m_App || !m_App->window || m_Context == EGL_NO_CONTEXT) return false;
    DestroySurface();
    m_Surface = eglCreateWindowSurface(m_Display, m_Config, m_App->window, nullptr);
    if (m_Surface == EGL_NO_SURFACE) {
        FIRE2D_ERROR("Android EGL: window surface creation failed");
        return false;
    }
    if (!eglMakeCurrent(m_Display, m_Surface, m_Surface, m_Context)) {
        FIRE2D_ERROR("Android EGL: eglMakeCurrent failed");
        eglDestroySurface(m_Display, m_Surface);
        m_Surface = EGL_NO_SURFACE;
        return false;
    }
    eglSwapInterval(m_Display, m_VsyncMode == VsyncMode::Hardware ? 1 : 0);
    UpdateSize();
    FIRE2D_INFO("Android EGL: GLES3 surface created");
    return true;
}

void AndroidWindowBackend::DestroySurface() {
    if (m_Display == EGL_NO_DISPLAY) return;
    eglMakeCurrent(m_Display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (m_Surface != EGL_NO_SURFACE) eglDestroySurface(m_Display, m_Surface);
    m_Surface = EGL_NO_SURFACE;
}

bool AndroidWindowBackend::ProcessEvent(bool block) {
    int events = 0;
    android_poll_source* source = nullptr;
    const int id = ALooper_pollOnce(block ? -1 : 0, nullptr, &events,
                                    reinterpret_cast<void**>(&source));
    if (id >= 0 && source) {
        source->process(m_App, source);
        return true;
    }
    if (m_App && m_App->destroyRequested) m_Destroyed = true;
    return false;
}

bool AndroidWindowBackend::PollEvents() {
    if (!m_App || m_Failed) return false;
    while (!m_Destroyed && !m_Failed && ProcessEvent(false)) {}

    // PAUSE и RESUME могут прийти в одной пачке. При восстановлении
    // Android может прислать RESUME раньше INIT_WINDOW и наоборот.
    while (!m_Destroyed && !m_Failed && IsMinimized()) {
        SetSuspended(true);
        if (!m_Destroyed) ProcessEvent(true);
    }
    if (m_Destroyed || m_Failed) return false;
    SetSuspended(false);
    return !m_Destroyed;
}

void AndroidWindowBackend::SwapBuffers() {
    if (m_Surface == EGL_NO_SURFACE) return;
    const auto started = std::chrono::steady_clock::now();
    if (eglSwapBuffers(m_Display, m_Surface) != EGL_TRUE) {
        const EGLint error = eglGetError();
        FIRE2D_ERROR("Android EGL: eglSwapBuffers failed, error " + std::to_string(error));
        m_Failed = true;
        return;
    }
    m_LastSwapSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();
}

void AndroidWindowBackend::UpdateSize() {
    if (!m_App || !m_App->window) return;
    const uint32_t width = (uint32_t)ANativeWindow_getWidth(m_App->window);
    const uint32_t height = (uint32_t)ANativeWindow_getHeight(m_App->window);
    if (width == m_Width && height == m_Height) return;
    m_Width = width;
    m_Height = height;
    if (m_OnResize) m_OnResize(m_Width, m_Height);
}

void AndroidWindowBackend::OnAppCmd(int32_t command) {
    switch (command) {
        case APP_CMD_INIT_WINDOW:
            if (!CreateSurface()) m_Failed = true;
            break;
        case APP_CMD_TERM_WINDOW:
            Input::detail::ResetTouchInput();
            SetSuspended(true);
            DestroySurface();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONTENT_RECT_CHANGED:
        case APP_CMD_CONFIG_CHANGED:
            UpdateSize();
            break;
        case APP_CMD_WINDOW_REDRAW_NEEDED:
            UpdateSize();
            if (m_OnResize) m_OnResize(m_Width, m_Height);
            break;
        case APP_CMD_GAINED_FOCUS:
            m_Focused = true;
            Notify(ApplicationEvent::FocusGained);
            break;
        case APP_CMD_LOST_FOCUS:
            m_Focused = false;
            Input::detail::ResetTouchInput();
            Notify(ApplicationEvent::FocusLost);
            break;
        case APP_CMD_PAUSE:
        case APP_CMD_STOP:
            m_Minimized = true;
            Input::detail::ResetTouchInput();
            SetSuspended(true);
            break;
        case APP_CMD_RESUME:
            m_Minimized = false;
            break;
        case APP_CMD_LOW_MEMORY:
            Notify(ApplicationEvent::LowMemory);
            break;
        case APP_CMD_DESTROY:
            m_Destroyed = true;
            break;
        default:
            break;
    }
}

int32_t AndroidWindowBackend::OnInputEvent(AInputEvent* event) {
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;

    const int32_t action = AMotionEvent_getAction(event);
    const int32_t type = action & AMOTION_EVENT_ACTION_MASK;
    const int32_t actionIndex = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    auto send = [&](size_t index, Input::TouchPhase phase) {
        Input::detail::OnTouch(AMotionEvent_getPointerId(event, index),
                               AMotionEvent_getX(event, index),
                               AMotionEvent_getY(event, index), phase);
    };

    switch (type) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            send((size_t)actionIndex, Input::TouchPhase::Began);
            return 1;
        case AMOTION_EVENT_ACTION_MOVE:
            for (size_t index = 0; index < AMotionEvent_getPointerCount(event); ++index)
                send(index, Input::TouchPhase::Moved);
            return 1;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            send((size_t)actionIndex, Input::TouchPhase::Ended);
            return 1;
        case AMOTION_EVENT_ACTION_CANCEL:
            for (size_t index = 0; index < AMotionEvent_getPointerCount(event); ++index)
                send(index, Input::TouchPhase::Canceled);
            return 1;
        default:
            return 1;
    }
}

} // namespace

std::unique_ptr<IWindowBackend> CreateWindowBackend(const WindowDesc& desc,
                                                     WindowSurface surface) {
    return std::make_unique<AndroidWindowBackend>(desc, surface);
}

} // namespace Fire2D::Platform
