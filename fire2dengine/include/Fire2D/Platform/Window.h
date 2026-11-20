#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"
#include <cstdint>
#include <functional>
#include <string>

struct GLFWwindow;

namespace Fire2D {

// Режим вертикальной синхронизации - явный контроль present-pacing
// (frame-loop в Application) + тест-инструмент:
//   Hardware - glfwSwapInterval(1): драйвер блокирует swap на vblank. Если
//              драйвер форсит vsync off (панель NVIDIA/AMD) - движок ловит
//              это (32 кадра быстрее половины refresh'а) и сам включает
//              software pacing как fallback. Дефолт.
//   Software - glfwSwapInterval(0) + движок ВСЕГДА сам пейсит кадр на refresh
//              по непрерывному wall-clock (детерминированный software vsync,
//              без оглядки на драйвер). Когда hw-vsync ненадёжен.
//   Off      - без vsync и без pacing: free-run (тысячи fps, dev-тест jitter'а).
enum class VsyncMode { Off, Hardware, Software };

struct WindowDesc {
    std::string title       = "Fire2D";
    uint32_t    width       = 1280;
    uint32_t    height      = 720;
    bool        fullscreen  = false;   // borderless-fullscreen на primary monitor
    bool        vsync       = true;    // false → VsyncMode::Off; true → vsyncMode
    VsyncMode   vsyncMode   = VsyncMode::Hardware;  // режим при vsync=true
    bool        resizable   = true;
    int         monitor     = 0;       // -1 = текущий primary monitor

    // Окно всегда создаётся скрытым. true: Application показывает его, когда
    // первый кадр уже нарисован - без пустого белого окна на время OnInit и
    // загрузки сцены (fullscreen включается там же). false: не показывается
    // вовсе и не забирает фокус - инструменты, тесты, захват кадров через
    // readback, которым нельзя появляться на рабочем столе и перехватывать ввод.
    bool        visible     = true;

    // Allow maximize state (Win+↑ / title bar maximize button / double-click
    // on title). Default true для backward compat. **Set false на Windows
    // если важно frame pacing**: maximized windows проходят через специальный
    // DWM code path (Multi-Plane Overlay) который имеет известные micro-jitter
    // bug'и. Exclusive fullscreen / regular windowed работают нормально, и
    // только "развёрнутое" состояние ломает frame timing.
    //
    // Когда false, на Windows кнопка maximize **системно отключается** через
    // снятие WS_MAXIMIZEBOX (становится greyed-out, не реагирует на клик).
    // Double-click on title bar и Win+↑ тоже не работают. На других платформах
    // polling-fallback в PollEvents restore'ит если каким-то образом maximize'нулось.
    bool        allowMaximize = true;

    // Override window-иконки: F2DI-блоб (см. IO/Icon/IconHeader.h; обычно
    // kIcon_<TARGET> от fire2d_add_icon). nullptr → дефолтная иконка движка
    // (kIcon_Default). Ставится через glfwSetWindowIcon при создании окна
    // (Windows + Linux/X11; no-op на web/macOS/Wayland). Байты должны жить
    // на время конструктора Window (embedded-массив статичен - всегда safe).
    const uint8_t* iconBlob     = nullptr;
    size_t         iconBlobSize = 0;

    // Manual frame cap. 0 = unlimited (vsync-driven если vsync=true). Полезно
    // когда vsync недостаточен или отключён: dev-тест на низком FPS (jitter
    // visibility), headless benchmark, мобильная battery preservation.
    // Обычно при targetFps > 0 vsync ставят false - иначе эффективный FPS =
    // min(refreshRate, targetFps), и vsync ждёт уже после targetFps wait'а.
    int         targetFps = 0;
};

// Что окно даёт рендеру: GL-контекст (GLES3-бэкенд) или поверхность без
// клиентского API (D3D12: устройство само создаёт swapchain по HWND).
enum class WindowSurface { OpenGLES, None };

class FIRE2D_EXPORT Window {
public:
    // Откуда взят GLES-контекст. Порядок попыток задаётся при сборке
    // (FIRE2D_RHI_BACKENDS, см. cmake/Fire2DRenderBackends.cmake):
    //   Native - родной драйвер (WGL/GLX/Cocoa); на Windows требует
    //            WGL_ARB_create_context_es2_profile.
    //   EGL    - ANGLE: EGL поверх D3D11 (Windows). Нужны libEGL.dll +
    //            libGLESv2.dll рядом с exe (fire2d_add_render_runtime).
    // Если провайдеры не сработали - окна нет, IsValid() == false.
    enum class GLContextApi { None, Native, EGL };

    explicit Window(const WindowDesc& desc, WindowSurface surface = WindowSurface::OpenGLES);
    ~Window();

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;

    // false = окно/контекст не создались (нет GLES-поддержки, RDP, ANGLE DLL
    // отсутствуют). Дальше Application не инициализируется.
    bool IsValid() const { return m_Handle != nullptr; }
    GLContextApi ContextApi() const { return m_ContextApi; }
    bool         HasGLContext() const { return m_ContextApi != GLContextApi::None; }
    // HWND окна (Windows), иначе nullptr - для устройств со своим swapchain'ом.
    void*        NativeWindowHandle() const;
    static const char* ContextApiName(GLContextApi api);

    void SwapBuffers();
    bool PollEvents(); // returns false on quit

    uint32_t Width()  const { return m_Width; }
    uint32_t Height() const { return m_Height; }
    float    Aspect() const {
        return (m_Height > 0) ? (float)m_Width / (float)m_Height : 1.0f;
    }
    // Fullscreen, запрошенный до показа окна, считается включённым.
    bool        IsFullscreen() const { return m_Fullscreen || m_FullscreenOnShow; }
    bool        IsVSync()      const { return m_VsyncMode != VsyncMode::Off; }
    VsyncMode   GetVsyncMode() const { return m_VsyncMode; }
    GLFWwindow* Native()       const { return m_Handle; }

    // Фокус ввода и свёрнутость окна (опрос GLFW) - например, чтобы ставить
    // игру на паузу, когда окно неактивно.
    bool IsFocused()   const;
    bool IsMinimized() const;

    // Показать окно (с фокусом) и включить отложенный fullscreen. Application
    // зовёт после первого кадра при WindowDesc::visible; повторный вызов - no-op.
    void Show();
    bool IsVisible() const;

    // Wall-время последнего SwapBuffers (swap + опц. DwmFlush), сек.
    // Полевая телеметрия: атрибуция кадровых стопов - блокирует present-путь
    // драйвера или game-код.
    double LastSwapSeconds() const { return m_LastSwapSec; }

    // Runtime mutation. Используется для in-game settings menu: пользователь
    // меняет resolution / fullscreen / vsync / title на лету.
    //
    // SetFullscreen - borderless-fullscreen на primary monitor (true) или
    // обратно в windowed (false). При переходе обратно восстанавливается
    // last-windowed size.
    void SetSize       (uint32_t width, uint32_t height);
    void SetFullscreen (bool fullscreen);
    void SetVSync      (bool vsync);            // compat: true→Hardware, false→Off
    void SetVsyncMode  (VsyncMode mode);
    void SetTitle      (const std::string& title);

    // Срабатывает синхронно из обработчика ресайза GLFW. На Windows Win32
    // входит в модальный цикл сообщений при ручном таскании границы -
    // Application::Run() заблокирован, поэтому рендер вызывается отсюда,
    // чтобы кадр перерисовывался прямо во время тяги.
    using ResizeCallback = std::function<void(uint32_t width, uint32_t height)>;
    void SetResizeCallback(ResizeCallback cb) { m_OnResize = std::move(cb); }

    // Возвращает loader указателей GL-функций для текущего контекста.
    // Используется RHI для инициализации (glad) и игнорируется бэкендами,
    // которым loader не нужен.
    static RHI::ProcLoaderFn GLProcLoader();

private:
    GLFWwindow*    m_Handle      = nullptr;
    GLContextApi   m_ContextApi  = GLContextApi::None;
    uint32_t       m_Width       = 0;
    uint32_t       m_Height      = 0;
    bool           m_Fullscreen  = false;
    bool           m_FullscreenOnShow = false;   // запрошен до показа: включится в Show()

    void ApplyFullscreen(bool fullscreen);
    VsyncMode      m_VsyncMode   = VsyncMode::Hardware;
    bool           m_AllowMaximize = true;
    // Сохраняем geometry windowed-режима - чтобы восстановить при
    // SetFullscreen(false) после SetFullscreen(true).
    int            m_WindowedX = 0, m_WindowedY = 0;
    uint32_t       m_WindowedW = 0, m_WindowedH = 0;
    double         m_LastSwapSec = 0.0;
    ResizeCallback m_OnResize;

    static void FramebufferSizeCallback(GLFWwindow* w, int width, int height);
    static void WindowRefreshCallback  (GLFWwindow* w);
    static void WindowMaximizeCallback (GLFWwindow* w, int maximized);
};

} // namespace Fire2D
