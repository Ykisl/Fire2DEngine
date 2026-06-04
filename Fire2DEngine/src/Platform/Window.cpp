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
    : m_Width(desc.width), m_Height(desc.height) {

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
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    m_Handle = glfwCreateWindow(
        (int)desc.width, (int)desc.height,
        desc.title.c_str(), nullptr, nullptr);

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
    glfwSwapInterval(1);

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
