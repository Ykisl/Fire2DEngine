#pragma once

#include "Fire2D/Platform/GraphicsOutput.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace Fire2D {

namespace Platform {
class IWindowBackend;
}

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
    // DWM code path (Multi-Plane Overlay) который имеет известный micro-jitter
    // bug'и. Exclusive fullscreen / regular windowed работают нормально, и
    // только «развёрнутое» состояние ломает frame timing.
    //
    // Когда false, на Windows кнопка maximize **системно отключается** через
    // снятие WS_MAXIMIZEBOX (становится greyed-out, не реагирует на клик).
    // Double-click on title bar и Win+↑ тоже не работают. На других платформах
    // polling-fallback в PollEvents restore'ит если каким-то образом maximize'нулось.
    bool        allowMaximize = true;

    // Override window-иконки: F2DI-блоб (см. IO/Icon/IconHeader.h; обычно
    // kIcon_<TARGET> от fire2d_add_icon). nullptr → дефолтная иконка движка
    // (kIcon_Default). Байты должны жить на время конструктора Window
    // (embedded-массив статичен - всегда safe).
    const uint8_t* iconBlob     = nullptr;
    size_t         iconBlobSize = 0;

    // Manual frame cap. 0 = unlimited (vsync-driven если vsync=true). Полезно
    // когда vsync недоступен или отключён: dev-тест на низком FPS (jitter
    // visibility), headless benchmark, мобильная battery preservation.
    // Обычно при targetFps > 0 vsync ставят false - иначе эффективный FPS =
    // min(refreshRate, targetFps), и vsync ждёт уже после targetFps wait'а.
    int         targetFps = 0;
};

// Что окно даёт рендеру: GL-контекст (GLES3-бэкенд) или поверхность без
// клиентского API (D3D12: устройство само создаёт swapchain по HWND).
enum class WindowSurface { OpenGLES, None };

class FIRE2D_EXPORT Window final : public IWindowGraphicsOutput {
public:
    // Откуда взят GLES-контекст. Порядок попыток задаётся при сборке
    // (FIRE2D_RHI_BACKENDS, см. cmake/Fire2DRenderBackends.cmake):
    //   Native - родной драйвер (WGL/GLX/Cocoa); на Windows требует
    //            WGL_ARB_create_context_es2_profile.
    //   EGL    - EGL-провайдер: ANGLE на Windows, системный EGL на Android.
    enum class GLContextApi { None, Native, EGL };

    explicit Window(const WindowDesc& desc, WindowSurface surface = WindowSurface::OpenGLES);
    ~Window() override;

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;

    GLContextApi ContextApi() const;
    static const char* ContextApiName(GLContextApi api);

    bool IsValid() const override;
    uint32_t Width() const override;
    uint32_t Height() const override;
    void SwapBuffers() override;
    // HWND на Windows, ANativeWindow на Android, иначе nullptr при отсутствии
    // нативной поверхности. Используется устройствами со своим swapchain'ом.
    void* NativeWindowHandle() const override;
    void* PlatformWindowHandle() const override;
    RHI::ProcLoaderFn GLProcLoader() const override;
    double RefreshRate() const override;
    double LastSwapSeconds() const override;
    GraphicsOutputFeatures GetGraphicsOutputFeatures() const override;

    bool PollEvents() override;
    bool IsFullscreen() const override;
    bool IsVSync() const override;
    VsyncMode GetVsyncMode() const override;
    bool IsFocused() const override;
    bool IsMinimized() const override;
    bool IsVisible() const override;

    // Показать окно (с фокусом) и включить отложенный fullscreen. Application
    // зовёт после первого кадра при WindowDesc::visible; повторный вызов - no-op.
    void Show() override;
    void SetSize(uint32_t width, uint32_t height) override;
    void SetFullscreen(bool fullscreen) override;
    void SetVSync(bool vsync) override;
    void SetVsyncMode(VsyncMode mode) override;
    void SetTitle(const std::string& title) override;

    // Срабатывает синхронно из обработчика ресайза платформенного backend'а.
    // На Windows Win32 входит в модальный цикл сообщений при ручном таскании
    // границы - Application::Run() заблокирован, поэтому рендер вызывается из
    // callback'а, чтобы кадр перерисовывался прямо во время тяги.
    using ResizeCallback = IWindowGraphicsOutput::ResizeCallback;
    void SetResizeCallback(ResizeCallback callback) override;
    void SetLifecycleCallback(LifecycleCallback callback) override;

private:
    std::unique_ptr<Platform::IWindowBackend> m_Backend;
};

} // namespace Fire2D
