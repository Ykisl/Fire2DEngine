#include "Fire2D/Platform/Window.h"
#include "Fire2D/Platform/PlatformTime.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/Input.h"
#include "Fire2D/IO/Icon/IconHeader.h"
#include "Fire2D/IO/Icon/IconImageEntry.h"
#ifdef FIRE2D_HAS_DEFAULT_ICON
    #include "Fire2D/Platform/IconDefault.h"
#endif

#include <chrono>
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

namespace Fire2D {

// Override window-иконки, регистрируемый из exe на static-init (генерит
// Fire2DIconc --emit-cpp --register). Глобал zero-init'ится ДО любого
// dynamic-init, так что регистрация exe-стороны успевает до создания окна.
// Precedence в ctor: WindowDesc::iconBlob > этот override > kIcon_Default.
namespace {
    const uint8_t* g_IconOverride     = nullptr;
    std::size_t    g_IconOverrideSize = 0;
}
namespace Platform {
    void SetWindowIconOverride(const uint8_t* blob, std::size_t size) {
        g_IconOverride = blob; g_IconOverrideSize = size;
    }
}

static int s_GlfwInitRefCount = 0;

static void GlfwErrorCallback(int code, const char* desc) {
    (void)code;
    FIRE2D_ERROR(desc ? desc : "unknown glfw error");
}

Window::Window(const WindowDesc& desc)
    : m_Width(desc.width), m_Height(desc.height),
      m_Fullscreen(desc.fullscreen),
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

    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, desc.visible ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUSED, desc.visible ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, desc.visible ? GLFW_TRUE : GLFW_FALSE);

    GLFWmonitor* monitor = nullptr;
    int          createW = (int)desc.width;
    int          createH = (int)desc.height;
    if (desc.fullscreen) {
        // Borderless fullscreen: берём video mode primary monitor'а, окно
        // создаётся в его разрешении без декораций.
        monitor = glfwGetPrimaryMonitor();
        if (monitor) {
            if (const GLFWvidmode* mode = glfwGetVideoMode(monitor)) {
                createW = mode->width;
                createH = mode->height;
                glfwWindowHint(GLFW_RED_BITS,     mode->redBits);
                glfwWindowHint(GLFW_GREEN_BITS,   mode->greenBits);
                glfwWindowHint(GLFW_BLUE_BITS,    mode->blueBits);
                glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
            }
        }
    }

    m_Handle = glfwCreateWindow(createW, createH, desc.title.c_str(), monitor, nullptr);

    if (!m_Handle) {
        FIRE2D_ERROR("glfwCreateWindow failed");
        return;
    }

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
        if (!blob) { blob = Platform::kIcon_Default; blobSize = Platform::kIcon_Default_Size; }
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
    glfwSetFramebufferSizeCallback(m_Handle, &Window::FramebufferSizeCallback);
    // WM_PAINT во время модального resize на Windows.
    glfwSetWindowRefreshCallback(m_Handle, &Window::WindowRefreshCallback);
    glfwSetWindowMaximizeCallback(m_Handle, &Window::WindowMaximizeCallback);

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
            Input::detail::OnKey(key, action == GLFW_PRESS);
        });
    glfwSetMouseButtonCallback(m_Handle,
        [](GLFWwindow*, int btn, int action, int) {
            Input::detail::OnMouseButton(btn, action == GLFW_PRESS);
        });
    glfwSetCursorPosCallback(m_Handle,
        [](GLFWwindow*, double x, double y) {
            Input::detail::OnMouseMove(x, y);
        });
    glfwSetScrollCallback(m_Handle,
        [](GLFWwindow*, double dx, double dy) {
            Input::detail::OnScroll(dx, dy);
        });

    glfwMakeContextCurrent(m_Handle);
    glfwSwapInterval(m_VsyncMode == VsyncMode::Hardware ? 1 : 0);

    // Запоминаем geometry windowed-positionа - нужно при возврате из
    // fullscreen в SetFullscreen(false).
    if (!desc.fullscreen) {
        glfwGetWindowPos(m_Handle, &m_WindowedX, &m_WindowedY);
    }

    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(m_Handle, &fbw, &fbh);
    m_Width  = (uint32_t)fbw;
    m_Height = (uint32_t)fbh;

    FIRE2D_INFO("Window created, GL context current");
}

Window::~Window() {
    if (m_Handle) {
        glfwDestroyWindow(m_Handle);
        m_Handle = nullptr;
    }
    if (--s_GlfwInitRefCount == 0) {
        glfwTerminate();
    }
}

void Window::SwapBuffers() {
    if (!m_Handle) {
        return;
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
        Platform::CompositorWaitVSync();
    }

    m_LastSwapSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - t0).count();
}

bool Window::PollEvents() {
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

RHI::ProcLoaderFn Window::GLProcLoader() {
    return reinterpret_cast<RHI::ProcLoaderFn>(&glfwGetProcAddress);
}

void Window::SetSize(uint32_t width, uint32_t height) {
    if (!m_Handle || width == 0 || height == 0) return;
    if (!m_Fullscreen) {
        m_WindowedW = width;
        m_WindowedH = height;
    }
    glfwSetWindowSize(m_Handle, (int)width, (int)height);
    // m_Width/m_Height обновятся в FramebufferSizeCallback.
}

bool Window::IsFocused() const {
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_FOCUSED) != 0;
}

bool Window::IsMinimized() const {
    return m_Handle && glfwGetWindowAttrib(m_Handle, GLFW_ICONIFIED) != 0;
}

void Window::SetFullscreen(bool fullscreen) {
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
    glfwSwapInterval(m_VsyncMode == VsyncMode::Hardware ? 1 : 0);
}

void Window::SetVSync(bool vsync) {
    SetVsyncMode(vsync ? VsyncMode::Hardware : VsyncMode::Off);
}

void Window::SetVsyncMode(VsyncMode mode) {
    m_VsyncMode = mode;
    // Только Hardware блокирует swap драйвером; Software/Off → interval 0
    // (Software пейсится в Application по wall-clock'у).
    if (m_Handle) glfwSwapInterval(mode == VsyncMode::Hardware ? 1 : 0);
}

void Window::SetTitle(const std::string& title) {
    if (m_Handle) glfwSetWindowTitle(m_Handle, title.c_str());
}

void Window::FramebufferSizeCallback(GLFWwindow* w, int width, int height) {
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
    if (!self) return;
    self->m_Width  = (uint32_t)width;
    self->m_Height = (uint32_t)height;
    if (self->m_OnResize) self->m_OnResize(self->m_Width, self->m_Height);
}

void Window::WindowRefreshCallback(GLFWwindow* w) {
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
    if (!self) return;
    // Подтянуть актуальный размер (на случай, если WM_PAINT пришёл без WM_SIZE).
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(w, &fbw, &fbh);
    self->m_Width  = (uint32_t)fbw;
    self->m_Height = (uint32_t)fbh;
    if (self->m_OnResize) self->m_OnResize(self->m_Width, self->m_Height);
}

void Window::WindowMaximizeCallback(GLFWwindow* w, int maximized) {
    if (!maximized) return;
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
    if (!self || self->m_AllowMaximize) return;
    // Fast-path restore (на Windows кнопка уже системно отключена, но callback
    // ловит programmatic glfwMaximizeWindow / Win+↑ если каким-то путём прошло).
    glfwRestoreWindow(w);
}

} // namespace Fire2D
