#include "../WindowBackend.h"
#include "InputMapping_GLFW.h"
#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/IO/Icon/IconHeader.h"
#include "Fire2D/IO/Icon/IconImageEntry.h"
#ifdef FIRE2D_HAS_DEFAULT_ICON
    #include "Fire2D/Platform/IconDefault.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <GLFW/glfw3.h>

#ifdef _WIN32
    // glfwGetWin32Window нужен для отключения maximize-box (WS_MAXIMIZEBOX) -
    // см. SetupWindowStyle ниже. Present-синхронизация (бывший DwmFlush) уехала
    // в Platform::CompositorWaitVSync (Platform/Win32/PlatformTime_Win32.cpp).
    #define GLFW_EXPOSE_NATIVE_WIN32
    #include <GLFW/glfw3native.h>
    #include <windows.h>
#endif

namespace Fire2D::Platform {

// Override window-иконки, регистрируемый из exe на static-init (генерит
// Fire2DIconc --emit-cpp --register). Глобал zero-init'ится ДО любого
// dynamic-init, так что регистрация exe-стороны успевает до создания окна.
// Precedence в ctor: WindowDesc::iconBlob > этот override > kIcon_Default.
namespace {
    const uint8_t* g_IconOverride     = nullptr;
    std::size_t    g_IconOverrideSize = 0;
}
void SetWindowIconOverride(const uint8_t* blob, std::size_t size) {
    g_IconOverride = blob; g_IconOverrideSize = size;
}

static int s_GlfwInitRefCount = 0;

static void GlfwErrorCallback(int code, const char* desc) {
    (void)code;
    FIRE2D_ERROR(desc ? desc : "unknown glfw error");
}

// Хинты GLES-контекста для конкретного провайдера. GLFW читает
// GLFW_CONTEXT_CREATION_API в glfwInit(), поэтому смена провайдера требует
// полного terminate+init (см. Window ctor).
static void ApplyGLContextHints(bool useEGL) {
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#if defined(_WIN32) && defined(FIRE2D_HAS_GL_ANGLE)
    if (useEGL) {
        glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
    }
#else
    (void)useEGL;
#endif
}

// FIRE2D_GL_PROVIDER=native[,angle] - форсировать порядок провайдеров
// (диагностика и тесты). Пусто/неизвестно = штатный порядок из сборки.
// Формат: список через запятую, например "angle" (только ANGLE),
// "angle,native" (сначала ANGLE, при неудаче - родной драйвер).
static std::vector<int> ForcedGLProviders() {
    std::vector<int> out;
    const char* env = std::getenv("FIRE2D_GL_PROVIDER");
    if (!env || !*env) return out;

    std::string list(env);
    std::size_t start = 0;
    while (start <= list.size()) {
        const std::size_t comma = list.find(',', start);
        std::string item = list.substr(start, comma == std::string::npos
                                                  ? std::string::npos
                                                  : comma - start);
        start = (comma == std::string::npos) ? list.size() + 1 : comma + 1;
        // trim
        const auto b = item.find_first_not_of(" \t");
        const auto e = item.find_last_not_of(" \t");
        if (b == std::string::npos) continue;
        item = item.substr(b, e - b + 1);
        if (item == "native")      out.push_back(0);
        else if (item == "angle")  out.push_back(1);
        else if (item == "egl")    out.push_back(1);
        else {
            FIRE2D_WARN(std::string("FIRE2D_GL_PROVIDER: unknown provider '") +
                        item + "' (expected native|angle)");
        }
    }
    return out;
}

// Загрузка ANGLE строго из папки exe. Без этого GLFW грузит 'libEGL.dll' по
// имени, и Windows может подхватить ЧУЖУЮ копию из PATH (например
// G:\Oculus\Support\...\libEGL.dll) - версия/поведение не наши. Загруженный
// модуль с тем же базовым именем потом возвращается и GLFW'у.
// Возвращает true если обе наши DLL найдены и загружены.
static bool PinLocalAngleDlls() {
#ifdef _WIN32
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) return false;
    std::wstring dir(exePath);
    const std::size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    dir.resize(slash);

    const wchar_t* kDlls[] = { L"libEGL.dll", L"libGLESv2.dll" };
    bool allLoaded = true;
    for (const wchar_t* dll : kDlls) {
        const std::wstring path = dir + L"\\" + dll;
        if (!LoadLibraryW(path.c_str())) {
            allLoaded = false;
        }
    }
    return allLoaded;
#else
    return false;
#endif
}

class GlfwWindowBackend final : public IWindowBackend {
public:
    GlfwWindowBackend(const WindowDesc& desc, WindowSurface surface);
    ~GlfwWindowBackend() override;

    bool IsValid() const override { return m_Handle != nullptr; }
    Window::GLContextApi ContextApi() const override { return m_ContextApi; }
    bool HasGLContext() const { return m_ContextApi != Window::GLContextApi::None; }
    void* NativeWindowHandle() const override;
    void* PlatformWindowHandle() const override { return m_Handle; }
    RHI::ProcLoaderFn GLProcLoader() const override;

    void SwapBuffers() override;
    bool PollEvents() override;

    uint32_t Width() const override { return m_Width; }
    uint32_t Height() const override { return m_Height; }
    bool IsFullscreen() const override { return m_Fullscreen || m_FullscreenOnShow; }
    VsyncMode GetVsyncMode() const override { return m_VsyncMode; }
    double RefreshRate() const override {
        int monitorCount = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&monitorCount);
        GLFWmonitor* monitor = nullptr;
        if (m_Monitor >= 0 && m_Monitor < monitorCount) monitor = monitors[m_Monitor];
        if (!monitor) monitor = glfwGetPrimaryMonitor();
        if (!monitor) return 0.0;
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        return mode && mode->refreshRate > 0 ? (double)mode->refreshRate : 0.0;
    }
    bool IsFocused() const override;
    bool IsMinimized() const override;
    bool IsVisible() const override;
    double LastSwapSeconds() const override { return m_LastSwapSec; }
    GraphicsOutputFeatures GetGraphicsOutputFeatures() const override {
        GraphicsOutputFeatures features =
            GraphicsOutputFeatureBit(GraphicsOutputFeature::WindowEvents) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::WindowManagement) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::Resizing) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::Fullscreen) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::VSync) |
            GraphicsOutputFeatureBit(GraphicsOutputFeature::DisplayRefreshRate);
        if (HasGLContext())
            features |= GraphicsOutputFeatureBit(GraphicsOutputFeature::OpenGLESContext);
        if (NativeWindowHandle())
            features |= GraphicsOutputFeatureBit(GraphicsOutputFeature::NativeWindow);
        return features;
    }

    void Show() override;
    void SetSize(uint32_t width, uint32_t height) override;
    void SetFullscreen(bool fullscreen) override;
    void SetVSync(bool vsync);
    void SetVsyncMode(VsyncMode mode) override;
    void SetTitle(const std::string& title) override;
    void SetResizeCallback(Window::ResizeCallback callback) override { m_OnResize = std::move(callback); }

private:
    void ApplyFullscreen(bool fullscreen);

    static void FramebufferSizeCallback(GLFWwindow* window, int width, int height);
    static void WindowRefreshCallback(GLFWwindow* window);
    static void WindowMaximizeCallback(GLFWwindow* window, int maximized);

    int             m_Monitor = 0;
    GLFWwindow*     m_Handle = nullptr;
    Window::GLContextApi m_ContextApi = Window::GLContextApi::None;
    uint32_t        m_Width = 0;
    uint32_t        m_Height = 0;
    bool            m_Fullscreen = false;
    bool            m_FullscreenOnShow = false;
    VsyncMode       m_VsyncMode = VsyncMode::Hardware;
    bool            m_AllowMaximize = true;
    int             m_WindowedX = 0, m_WindowedY = 0;
    uint32_t        m_WindowedW = 0, m_WindowedH = 0;
    double          m_LastSwapSec = 0.0;
    Window::ResizeCallback m_OnResize;
};

GlfwWindowBackend::GlfwWindowBackend(const WindowDesc& desc, WindowSurface surface)
    : m_Monitor(desc.monitor), m_Width(desc.width), m_Height(desc.height),
      m_Fullscreen(false), m_FullscreenOnShow(desc.fullscreen),
      m_VsyncMode(desc.vsync ? desc.vsyncMode : VsyncMode::Off),
      m_AllowMaximize(desc.allowMaximize),
      m_WindowedW(desc.width), m_WindowedH(desc.height) {

    if (s_GlfwInitRefCount == 0) {
        glfwSetErrorCallback(&GlfwErrorCallback);
        if (!glfwInit()) {
            FIRE2D_ERROR("glfwInit failed");
            return;
        }
    }
    ++s_GlfwInitRefCount;

    // --- Общие (не зависящие от провайдера) хинты --------------------------
    // Окно всегда скрытое и оконное: показывает его Application после первого
    // кадра (Show), там же включается fullscreen - окно на мониторе GLFW
    // показывает сразу при создании, мимо GLFW_VISIBLE.
    auto applyCommonHints = [&desc]() {
        glfwWindowHint(GLFW_RESIZABLE,      desc.resizable ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE,        GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUSED,        GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW,  desc.visible ? GLFW_TRUE : GLFW_FALSE);
    };

    const int createW = (int)desc.width;
    const int createH = (int)desc.height;

    // --- Провайдеры контекста: порядок = приоритет -------------------------
    // native (WGL/GLX драйвера) → ANGLE (EGL поверх D3D11, Windows).
    // Какие из них вообще собраны, решает FIRE2D_RHI_BACKENDS в CMake.
    std::vector<int> providers;   // 0 = native, 1 = EGL/ANGLE
#if !defined(_WIN32) || defined(FIRE2D_HAS_GL_NATIVE)
    providers.push_back(0);
#endif
#if defined(_WIN32) && defined(FIRE2D_HAS_GL_ANGLE)
    // ANGLE в авто-порядок попадает только если НАШИ DLL лежат рядом с exe:
    // иначе можно незаметно подхватить чужой libEGL.dll из PATH.
    if (PinLocalAngleDlls()) {
        providers.push_back(1);
    } else {
        FIRE2D_WARN("ANGLE DLLs (libEGL.dll/libGLESv2.dll) not found next to "
                    "the exe - EGL provider skipped (force it with "
                    "FIRE2D_GL_PROVIDER=angle).");
    }
#endif
    if (providers.empty()) {
        providers.push_back(0);   // safety: хотя бы родной путь
    }
    const bool glSurface = surface == WindowSurface::OpenGLES;
    if (!glSurface) providers = { 0 };   // без GL-контекста провайдеры не нужны

    const std::vector<int> forced = glSurface ? ForcedGLProviders() : std::vector<int>{};
    if (!forced.empty()) {
        FIRE2D_INFO("FIRE2D_GL_PROVIDER override: using explicit provider list");
        providers = forced;
        // Явный запрос: наши DLL грузим, если есть, но PATH не запрещаем.
        if (std::find(providers.begin(), providers.end(), 1) != providers.end()) {
            PinLocalAngleDlls();
        }
    }

    for (std::size_t i = 0; i < providers.size() && !m_Handle; ++i) {
        const bool useEGL = providers[i] != 0;
        if (i > 0) {
            // Смена провайдера: hint читается в glfwInit(), поэтому полный
            // ре-инит. Refcount сбрасываем (мы единственные держим init).
            glfwTerminate();
            s_GlfwInitRefCount = 0;
            glfwSetErrorCallback(&GlfwErrorCallback);
            if (!glfwInit()) {
                FIRE2D_ERROR("glfwInit failed on context-provider fallback");
                break;
            }
            ++s_GlfwInitRefCount;
            FIRE2D_WARN(std::string("GL context: retrying via ") +
                        (useEGL ? "ANGLE/EGL (D3D11)" : "native driver"));
        }

        applyCommonHints();
        if (glSurface) ApplyGLContextHints(useEGL);
        else           glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

        m_Handle = glfwCreateWindow(createW, createH, desc.title.c_str(),
                                    nullptr, nullptr);
        if (m_Handle && glSurface) {
            m_ContextApi = useEGL ? Window::GLContextApi::EGL : Window::GLContextApi::Native;
        }
    }

    if (!m_Handle && !glSurface) {
        FIRE2D_ERROR("Window creation failed (surface without a client API)");
        return;
    }
    if (!m_Handle) {
        // Внятный текст вместо assert'а GLFW ниже по стеку.
        FIRE2D_ERROR(
            "Window creation failed: no usable OpenGL ES context provider. "
            "Windows: update the GPU driver (it must expose "
            "WGL_ARB_create_context_es2_profile), do not run over RDP, or put "
            "ANGLE (libEGL.dll + libGLESv2.dll) next to the exe. "
            "Diagnostics: FIRE2D_GL_PROVIDER=native|angle.");
        return;
    }

    if (glSurface)
        FIRE2D_INFO(std::string("GL context provider: ") + Window::ContextApiName(m_ContextApi));

    // Window-иконка: override проекта (desc.iconBlob) или дефолт движка
    // (kIcon_Default). F2DI-блоб → GLFWimage[] → glfwSetWindowIcon. Пиксели
    // top-down RGBA8 = layout GLFW (БЕЗ flip - иконка минует RHI/GL upload).
    // No-op на web/macOS/Wayland (там нужен favicon / .icns / .desktop).
#ifndef __EMSCRIPTEN__
    {
        const uint8_t* blob = desc.iconBlob;
        std::size_t    blobSize = desc.iconBlobSize;
        if (!blob && g_IconOverride) { blob = g_IconOverride; blobSize = g_IconOverrideSize; }
#ifdef FIRE2D_HAS_DEFAULT_ICON
        if (!blob) { blob = kIcon_Default; blobSize = kIcon_Default_Size; }
#endif
        if (blob && blobSize >= sizeof(IO::IconHeader)) {
            IO::IconHeader h{};
            std::memcpy(&h, blob, sizeof(h));
            if (std::memcmp(h.magic, IO::kIconBinaryMagic, 4) == 0 && h.count > 0) {
                const auto* entries = reinterpret_cast<const IO::IconImageEntry*>(
                    blob + sizeof(IO::IconHeader));
                std::vector<GLFWimage> imgs;
                for (uint16_t i = 0; i < h.count; ++i) {
                    const std::size_t px = (std::size_t)entries[i].width * entries[i].height * 4;
                    if ((std::size_t)entries[i].dataOffset + px > blobSize) continue; // bounds-safe
                    GLFWimage gi;
                    gi.width  = entries[i].width;
                    gi.height = entries[i].height;
                    gi.pixels = const_cast<unsigned char*>(blob + entries[i].dataOffset);
                    imgs.push_back(gi);
                }
                if (!imgs.empty())
                    glfwSetWindowIcon(m_Handle, (int)imgs.size(), imgs.data());
            }
        }
    }
#endif

    glfwSetWindowUserPointer(m_Handle, this);
    glfwSetFramebufferSizeCallback(m_Handle, &GlfwWindowBackend::FramebufferSizeCallback);
    // WM_PAINT во время модального resize на Windows.
    glfwSetWindowRefreshCallback(m_Handle, &GlfwWindowBackend::WindowRefreshCallback);
    glfwSetWindowMaximizeCallback(m_Handle, &GlfwWindowBackend::WindowMaximizeCallback);

#ifdef _WIN32
    // Системное отключение кнопки maximize и связанных action'ов (double-click
    // title bar, Win+↑) - снимаем WS_MAXIMIZEBOX из window style. Это бьётся
    // с известным Windows DWM Multi-Plane-Overlay jitter'ом в maximized state.
    if (!desc.allowMaximize) {
        HWND hwnd = glfwGetWin32Window(m_Handle);
        if (hwnd) {
            LONG style = GetWindowLongW(hwnd, GWL_STYLE);
            SetWindowLongW(hwnd, GWL_STYLE, style & ~WS_MAXIMIZEBOX);
            // SetWindowPos с SWP_FRAMECHANGED перерисовывает non-client area
            // (title bar) чтобы maximize button visually пропал/greyed-out.
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                         SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
#endif

    // Input callbacks → Fire2D::Input::detail.
    glfwSetKeyCallback(m_Handle,
        [](GLFWwindow*, int key, int, int action, int) {
            if (action == GLFW_REPEAT) return;
            Input::detail::OnKey(MapGlfwKey(key), action == GLFW_PRESS);
        });
    glfwSetMouseButtonCallback(m_Handle,
        [](GLFWwindow*, int btn, int action, int) {
            Input::detail::OnMouseButton(MapGlfwMouseButton(btn), action == GLFW_PRESS);
        });
    glfwSetCursorPosCallback(m_Handle,
        [](GLFWwindow*, double x, double y) {
            Input::detail::OnMouseMove(x, y);
        });
    glfwSetCharCallback(m_Handle,
        [](GLFWwindow*, unsigned int codepoint) {
            Input::detail::OnChar(codepoint);
        });
    glfwSetScrollCallback(m_Handle,
        [](GLFWwindow*, double dx, double dy) {
            Input::detail::OnScroll(dx, dy);
        });

    if (HasGLContext()) {
        glfwMakeContextCurrent(m_Handle);
        glfwSwapInterval(m_VsyncMode == VsyncMode::Hardware ? 1 : 0);
    }

    // Запоминаем geometry windowed-positionа - нужно при возврате из
    // fullscreen в SetFullscreen(false).
    if (!desc.fullscreen) {
        glfwGetWindowPos(m_Handle, &m_WindowedX, &m_WindowedY);
    }

    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(m_Handle, &fbw, &fbh);
    m_Width  = (uint32_t)fbw;
    m_Height = (uint32_t)fbh;

    FIRE2D_INFO(HasGLContext() ? "Window created, GL context current"
                               : "Window created without a client API (the device owns the swapchain)");
}

GlfwWindowBackend::~GlfwWindowBackend() {
    if (m_Handle) {
        glfwDestroyWindow(m_Handle);
        m_Handle = nullptr;
    }
    if (--s_GlfwInitRefCount == 0) {
        glfwTerminate();
    }
}

void GlfwWindowBackend::SwapBuffers() {
    if (!m_Handle || !HasGLContext()) {
        return;   // без GL-контекста кадр показывает устройство (IRenderDevice::Present)
    }

    // Wall-время present-пути (swap + опц. DwmFlush) - для полевой
    // телеметрии: атрибуция кадровых стопов (driver block vs game code).
    const auto t0 = std::chrono::steady_clock::now();

    glfwSwapBuffers(m_Handle);

    // Windowed OpenGL на Windows презентит через DWM (legacy blit path, не
    // DXGI flip) - композитор показывает кадры неравномерно даже при идеальном
    // sim/dt: кадр N висит два refresh'а, N+1 и N+2 влетают в один. Видимый
    // микростаттер. Platform::CompositorWaitVSync (DwmFlush на Windows, no-op
    // на прочих) синхронизирует цикл с composition pass'ом - канонический фикс
    // (эмуляторы так и делают). Цена: +1 кадр latency. Только Hardware-режим в
    // окне: Software сам пейсит по wall-clock'у, fullscreen - independent flip
    // (DWM мимо), Off - free-run.
    if (m_VsyncMode == VsyncMode::Hardware && !m_Fullscreen) {
        CompositorWaitVSync();
    }

    m_LastSwapSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - t0).count();
}

bool GlfwWindowBackend::PollEvents() {
    if (!m_Handle) return false;
    glfwPollEvents();
    // Polling fallback для non-Windows платформ (на Windows кнопка уже
    // системно отключена через WS_MAXIMIZEBOX). Если каким-то API'шным
    // путём окно maximize'нулось - restore'им.
    if (!m_AllowMaximize && glfwGetWindowAttrib(m_Handle, GLFW_MAXIMIZED)) {
        glfwRestoreWindow(m_Handle);
    }
    return !glfwWindowShouldClose(m_Handle);
}

void* GlfwWindowBackend::NativeWindowHandle() const {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
    return m_Handle ? static_cast<void*>(glfwGetWin32Window(m_Handle)) : nullptr;
#else
    return nullptr;
#endif
}

RHI::ProcLoaderFn GlfwWindowBackend::GLProcLoader() const {
    return reinterpret_cast<RHI::ProcLoaderFn>(&glfwGetProcAddress);
}

void GlfwWindowBackend::SetSize(uint32_t width, uint32_t height) {
    if (!m_Handle || width == 0 || height == 0) return;
    if (!m_Fullscreen) {
        m_WindowedW = width;
        m_WindowedH = height;
    }
    glfwSetWindowSize(m_Handle, (int)width, (int)height);
    // m_Width/m_Height обновятся в FramebufferSizeCallback.
}

bool GlfwWindowBackend::IsFocused() const {
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_FOCUSED) != 0;
}

bool GlfwWindowBackend::IsMinimized() const {
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_ICONIFIED) != 0;
}

void GlfwWindowBackend::Show() {
    if (!m_Handle) return;
    if (m_FullscreenOnShow) {
        m_FullscreenOnShow = false;
        ApplyFullscreen(true);
    }
    glfwShowWindow(m_Handle);   // GLFW_FOCUS_ON_SHOW - с фокусом
}

bool GlfwWindowBackend::IsVisible() const {
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_VISIBLE) != 0;
}

void GlfwWindowBackend::SetFullscreen(bool fullscreen) {
    // До показа окна - только запомнить: включится в Show().
    if (m_Handle && !IsVisible()) {
        m_FullscreenOnShow = fullscreen;
        return;
    }
    ApplyFullscreen(fullscreen);
}

void GlfwWindowBackend::ApplyFullscreen(bool fullscreen) {
    if (!m_Handle || fullscreen == m_Fullscreen) return;

    if (fullscreen) {
        // Запомнить geometry windowed-режима для возврата.
        glfwGetWindowPos (m_Handle, &m_WindowedX, &m_WindowedY);
        int w = 0, h = 0;
        glfwGetWindowSize(m_Handle, &w, &h);
        m_WindowedW = (uint32_t)w;
        m_WindowedH = (uint32_t)h;

        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        if (!monitor) return;
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        if (!mode) return;
        glfwSetWindowMonitor(m_Handle, monitor,
                             0, 0, mode->width, mode->height, mode->refreshRate);
        m_Fullscreen = true;
    } else {
        glfwSetWindowMonitor(m_Handle, nullptr,
                             m_WindowedX, m_WindowedY,
                             (int)m_WindowedW, (int)m_WindowedH, 0);
        m_Fullscreen = false;
    }
    // VSync теряется при смене monitor - переустанавливаем.
    if (HasGLContext()) glfwSwapInterval(m_VsyncMode == VsyncMode::Hardware ? 1 : 0);
}

void GlfwWindowBackend::SetVSync(bool vsync) {
    SetVsyncMode(vsync ? VsyncMode::Hardware : VsyncMode::Off);
}

void GlfwWindowBackend::SetVsyncMode(VsyncMode mode) {
    m_VsyncMode = mode;
    // Только Hardware блокирует swap драйвером; Software/Off → interval 0
    // (Software пейсится в Application по wall-clock'у).
    if (m_Handle && HasGLContext()) glfwSwapInterval(mode == VsyncMode::Hardware ? 1 : 0);
}

void GlfwWindowBackend::SetTitle(const std::string& title) {
    if (m_Handle) glfwSetWindowTitle(m_Handle, title.c_str());
}

void GlfwWindowBackend::FramebufferSizeCallback(GLFWwindow* w, int width, int height) {
    auto* self = static_cast<GlfwWindowBackend*>(glfwGetWindowUserPointer(w));
    if (!self) return;
    self->m_Width  = (uint32_t)width;
    self->m_Height = (uint32_t)height;
    if (self->m_OnResize) self->m_OnResize(self->m_Width, self->m_Height);
}

void GlfwWindowBackend::WindowRefreshCallback(GLFWwindow* w) {
    auto* self = static_cast<GlfwWindowBackend*>(glfwGetWindowUserPointer(w));
    if (!self) return;
    // Подтянуть актуальный размер (на случай, если WM_PAINT пришёл без WM_SIZE).
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(w, &fbw, &fbh);
    self->m_Width  = (uint32_t)fbw;
    self->m_Height = (uint32_t)fbh;
    if (self->m_OnResize) self->m_OnResize(self->m_Width, self->m_Height);
}

void GlfwWindowBackend::WindowMaximizeCallback(GLFWwindow* w, int maximized) {
    if (!maximized) return;
    auto* self = static_cast<GlfwWindowBackend*>(glfwGetWindowUserPointer(w));
    if (!self || self->m_AllowMaximize) return;
    // Fast-path restore (на Windows кнопка уже системно отключена, но callback
    // ловит programmatic glfwMaximizeWindow / Win+↑ если каким-то путём прошло).
    glfwRestoreWindow(w);
}

std::unique_ptr<IWindowBackend> CreateWindowBackend(const WindowDesc& desc,
                                                     WindowSurface surface) {
    return std::make_unique<GlfwWindowBackend>(desc, surface);
}

} // namespace Fire2D::Platform
