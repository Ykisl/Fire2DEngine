#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"
#include <cstdint>
#include <functional>
#include <string>

struct GLFWwindow;

namespace Fire2D {

struct WindowDesc {
    std::string title = "Fire2D";
    uint32_t width  = 1280;
    uint32_t height = 720;
};

class FIRE2D_EXPORT Window {
public:
    explicit Window(const WindowDesc& desc);
    ~Window();

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;

    void SwapBuffers();
    bool PollEvents(); // returns false on quit

    uint32_t Width()  const { return m_Width; }
    uint32_t Height() const { return m_Height; }
    float    Aspect() const {
        return (m_Height > 0) ? (float)m_Width / (float)m_Height : 1.0f;
    }
    GLFWwindow* Native() const { return m_Handle; }

    // Срабатывает синхронно из обработчика ресайза GLFW. На Windows Win32
    // входит в модальный цикл сообщений при ручном таскании границы —
    // Application::Run() заблокирован, поэтому рендер вызывается отсюда,
    // чтобы кадр перерисовывался прямо во время тяги.
    using ResizeCallback = std::function<void(uint32_t width, uint32_t height)>;
    void SetResizeCallback(ResizeCallback cb) { m_OnResize = std::move(cb); }

    // Возвращает loader указателей GL-функций для текущего контекста.
    // Используется RHI для инициализации (glad) и игнорируется бэкендами,
    // которым loader не нужен.
    static RHI::ProcLoaderFn GLProcLoader();

private:
    GLFWwindow*    m_Handle = nullptr;
    uint32_t       m_Width  = 0;
    uint32_t       m_Height = 0;
    ResizeCallback m_OnResize;

    static void FramebufferSizeCallback(GLFWwindow* w, int width, int height);
    static void WindowRefreshCallback(GLFWwindow* w);
};

} // namespace Fire2D
