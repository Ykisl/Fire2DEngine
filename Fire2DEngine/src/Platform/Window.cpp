#include "Fire2D/Platform/Window.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Input/Input.h"

#include <GLFW/glfw3.h>

namespace Fire2D {

static int s_GlfwInitRefCount = 0;

static void GlfwErrorCallback(int code, const char* desc) {
    (void)code;
    FIRE2D_ERROR(desc ? desc : "unknown glfw error");
}

Window::Window(const WindowDesc& desc)
    : m_Width(desc.width), m_Height(desc.height),
      m_Fullscreen(desc.fullscreen), m_VSync(desc.vsync),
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

    glfwSetWindowUserPointer(m_Handle, this);
    glfwSetFramebufferSizeCallback(m_Handle, &Window::FramebufferSizeCallback);
    // WM_PAINT во время модального resize на Windows.
    glfwSetWindowRefreshCallback(m_Handle, &Window::WindowRefreshCallback);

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
    glfwSwapInterval(desc.vsync ? 1 : 0);

    // Запоминаем geometry windowed-positionа — нужно при возврате из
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
    if (m_Handle) glfwSwapBuffers(m_Handle);
}

bool Window::PollEvents() {
    if (!m_Handle) return false;
    glfwPollEvents();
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
    // VSync теряется при смене monitor — переустанавливаем.
    glfwSwapInterval(m_VSync ? 1 : 0);
}

void Window::SetVSync(bool vsync) {
    m_VSync = vsync;
    if (m_Handle) glfwSwapInterval(vsync ? 1 : 0);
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

} // namespace Fire2D
